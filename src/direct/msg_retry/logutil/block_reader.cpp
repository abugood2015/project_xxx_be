// Author: Larry Meng

#include "logutil/block_reader.h"

#include <stdio.h>

#include "logutil/coding.h"
#include "logutil/crc32c.h"

namespace logutil {

BlockReader::Reporter::~Reporter() {}
////////////////////////////////////////////////////////////////////////////////
BlockReader::BlockReader(PosixFile* file, Reporter* reporter, bool checksum, uint64_t initial_offset)
    : file_(file)
    , reporter_(reporter)
    , checksum_(checksum)
    , backing_store_(new char[kBlockSize])
    , buffer_()
    , eof_(false)
    , last_record_offset_(0)
    , last_record_end_offset_(0)
    , end_of_buffer_offset_(0)
    , initial_offset_(initial_offset)
    , resyncing_(initial_offset > 0) {}

BlockReader::~BlockReader() { delete[] backing_store_; }

void BlockReader::Reset(uint64_t initial_offset) {
    memset(backing_store_, 0x00, kBlockSize);
    buffer_.clear();
    eof_                    = false;
    last_record_offset_     = 0;
    last_record_end_offset_ = 0;
    end_of_buffer_offset_   = 0;
    initial_offset_         = initial_offset;
    resyncing_              = initial_offset > 0;
}

bool BlockReader::ReadRecord(Slice* record, std::string* scratch) {
    if (last_record_offset_ < initial_offset_) {
        if (!SkipToInitialBlock()) {
            return false;
        }
    }

    // 正确的记录应该如下：
    // <firstRecord, lastRecord>
    // <firstRecord, middleRecord(1个或多个), lastRecord>
    // <fullRecord>

    scratch->clear();
    record->clear();
    // 是否是分段的记录
    bool in_fragmented_record = false;  // 一开始没有处理读在中间的状态
    // 当前读取的逻辑记录的偏移
    // Record offset of the logical record that we're reading
    // 0 is a dummy value to make compilers happy
    uint64_t prospective_record_offset = 0;

    Slice fragment;  // 真正内容是位于内部缓存区buffer_
    // 一直读取下一条物理记录, 直到满足以下条件之一:
    // 1) 读到Full类型的记录, (清空之前积累的内容)此时返回true.
    // 2) 读到Last类型且完整的记录, 此时返回true.
    // 3) 读到文件末尾, 此时返回false.
    // 如果读到BadRecord, 那么会清空之前积累的内容(`scratch`变量),
    // 然后继续读取下一条.
    // 如果读到的记录位于初始offset之前, 也算是BadRecord.
    while (true) {
        // 读取一条物理记录
        const unsigned int record_type = ReadPhysicalRecord(&fragment);

        // 当前这条物理记录在文件的物理偏移
        // 记录下读入的物理record的起始位置
        // buffer_会在ReadPhysicalRecord中自偏移，实际上buffer_中存储的是当前Block
        // 还未解析的记录, 而end_of_buffer_offset_是当前Block的结束位置的偏移.
        // ReadPhysicalRecord may have only had an empty trailer remaining in
        // its internal buffer. Calculate the offset of the next physical record
        // now that it has returned, properly accounting for its header size.
        uint64_t physical_record_offset = end_of_buffer_offset_ - buffer_.size() - kHeaderSize - fragment.size();

        // 虽然block_start_location已经指向了一个record的开头,
        // 但是如果这个record是kMiddleType/kLastType, 那么就没有意义,
        // 这意味着读到了别人写的数据的中间部分.
        // 所以需要跳过无用的record
        if (resyncing_) {
            if (record_type == kMiddleType) {
                continue;
            } else if (record_type == kLastType) {
                resyncing_ = false;
                continue;
            } else {
                resyncing_ = false;
            }
        }
        // 到这里的时候，读取的就是一个完整的slice的开头了。
        // 所以这里才开始正常的处理。

        // "读在中间"的状态, 不应该遇到firstRecord和fullRecord.
        switch (record_type) {
            case kFullType:                  // 完整Record
                if (in_fragmented_record) {  // 如果处于"读在中间"的状态,
                                             // 应该报错.
                    // Handle bug in earlier versions of log::Writer where
                    // it could emit an empty kFirstType record at the tail end
                    // of a block followed by a kFullType or kFirstType record
                    // at the beginning of the next block.
                    if (!scratch->empty()) {
                        ReportCorruption(scratch->size(), "partial record without end(1)");
                    }
                }
                // 当为kFullType时, 物理记录和逻辑记录1:1的关系,
                // 所以offset也是一样的.
                prospective_record_offset = physical_record_offset;
                scratch->clear();
                *record                 = fragment;  // 此时内容是保存在内部缓冲区buffer_
                last_record_offset_     = prospective_record_offset;
                last_record_end_offset_ = physical_record_offset + kHeaderSize + fragment.size();
                return true;

            case kFirstType:
                // "读在中间"状态也不应该遇到kFirstType
                if (in_fragmented_record) {
                    // Handle bug in earlier versions of log::Writer where
                    // it could emit an empty kFirstType record at the tail end
                    // of a block followed by a kFullType or kFirstType record
                    // at the beginning of the next block.
                    if (!scratch->empty()) {
                        ReportCorruption(scratch->size(), "partial record without end(2)");
                    }
                }
                prospective_record_offset = physical_record_offset;
                scratch->assign(fragment.data(), fragment.size());
                in_fragmented_record = true;
                break;

            case kMiddleType:
                // 当遇到middle
                // type的时候。必然是"读在中间"状态。如果不是，报错！！
                if (!in_fragmented_record) {
                    ReportCorruption(fragment.size(), "missing start of fragmented record(1)");
                } else {
                    scratch->append(fragment.data(), fragment.size());
                }
                break;

            case kLastType:
                // 读到lastType的时候，也必然是处在"读在中间"的状态。如果不是，报错！！
                if (!in_fragmented_record) {
                    ReportCorruption(fragment.size(), "missing start of fragmented record(2)");
                } else {
                    scratch->append(fragment.data(), fragment.size());
                    *record                 = Slice(*scratch);
                    last_record_offset_     = prospective_record_offset;
                    last_record_end_offset_ = physical_record_offset + kHeaderSize + fragment.size();
                    return true;
                }
                break;

            case kEof:
                // 文件都读结束了, 还处在"读在中间"状态,
                // 说明写入的时候没有写入一个完整 的record. 没办法,
                // 直接向客户端返回没有完整的slice数据了.
                if (in_fragmented_record) {
                    // This can be caused by the writer dying immediately after
                    // writing a physical record but before completing the next;
                    // don't treat it as a corruption, just ignore the entire
                    // logical record.
                    scratch->clear();
                }
                return false;

            case kBadRecord:
                // 如果读到了坏的record, 又刚好处理"读在中间"的状态,
                // 那么继续读下一条记录.
                // 如果这个record不是在读的record范围里面(指定了初始偏移),
                // 那么继续读下一条记录.
                if (in_fragmented_record) {
                    ReportCorruption(scratch->size(), "error in middle of record");
                    in_fragmented_record = false;
                    scratch->clear();
                }
                break;

            // 不应该有其他type, 直接报错!!
            // 然后继续读下一条记录.
            default: {
                char buf[40];
                snprintf(buf, sizeof(buf), "unknown record type %u", record_type);
                ReportCorruption((fragment.size() + (in_fragmented_record ? scratch->size() : 0)), buf);
                in_fragmented_record = false;
                scratch->clear();
                break;
            }
        }  // switch
    }      // while
    return false;
}

uint64_t BlockReader::LastRecordOffset() { return last_record_offset_; }
uint64_t BlockReader::LastRecordEndOffset() { return last_record_end_offset_; }
////////////////////////////////////////////////////////////////////////////////
bool BlockReader::SkipToInitialBlock() {
    const size_t offset_in_block = initial_offset_ % kBlockSize;
    // 跳过kBlockSize的整数倍
    uint64_t block_start_location = initial_offset_ - offset_in_block;

    // initial_offset_的尾巴不够长了(头都装不下)
    // Don't search a block if we'd be in the trailer
    // 原来的代码
    // if (offset_in_block > kBlockSize - 6) {
    //   block_start_location += kBlockSize;
    // }
    // (场景1): 当发生leftover == 6时，这个时候
    // block_start_location不会往前移动。那么后面在读的时候，仍然会从这个
    // 需要被跳过的block开始读。只不过因为 type == kZeroType && length == 0
    // 而被当成是BadRecord, 直接被跳过.
    // 这里不能用<=
    if (kBlockSize < (kHeaderSize + offset_in_block)) {
        // 跑到下一个Block的开头
        block_start_location += kBlockSize;
    }

    end_of_buffer_offset_ = block_start_location;

    // Skip to start of first block that can contain the initial record
    // Status skip_status = file_->Skip(block_start_location);
    Status skip_status = file_->SkipFirst(block_start_location);
    if (!skip_status.ok()) {
        ReportDrop(block_start_location, skip_status);
        return false;
    }

    return true;
}

unsigned int BlockReader::ReadPhysicalRecord(Slice* result) {
    // 边写边读的情况下要跨过空白的情况
    // 注意: 在读之前而不是读之后判断当前尾部的情况!
    size_t trailer = kBlockSize - end_of_buffer_offset_ % kBlockSize;

    while (true) {
        // 两种情况下该条件成立:
        // 1.出现在第一次read, 因为buffer_在reader的构造函数里是初始化空.
        // 2.上次read是一个FULL类型的record,
        // 那么当前读到record后面剩余的内容为6个0的trailer.
        if (buffer_.size() < kHeaderSize) {
            if (!eof_) {  // 没有读到文件的末尾或没有出错
                Status status;
                // Last read was a full read, so this is a trailer to skip
                // 清空buffer_, 存储下一个Block.
                buffer_.clear();
                if (trailer >= kHeaderSize) {
                    // 从文件每次读取一个Block,
                    // Status status = file_->SequentialRead(kBlockSize,
                    // &buffer_,
                    //                                       backing_store_);
                    status = file_->SequentialRead(trailer, &buffer_, backing_store_);
                } else {  // 跳过再读
                    status = file_->Skip(trailer);
                    if (!status.ok()) {  // 读取失败
                        buffer_.clear();
                        ReportDrop(trailer, status);
                        eof_ = true;  // 将eof_设置为true, 终止文件的解析.
                        return kEof;
                    }
                    end_of_buffer_offset_ += trailer;
                    status = file_->SequentialRead(kBlockSize, &buffer_, backing_store_);
                }
                // 当前Block结束位置的偏移
                end_of_buffer_offset_ += buffer_.size();
                // // debug
                // printf(
                //     "buffer_size:%ld end_of_buffer_offset_: %lu
                //     trailer:%ld\n", buffer_.size(), end_of_buffer_offset_,
                //     trailer);
                if (!status.ok()) {  // 读取失败
                    buffer_.clear();
                    ReportDrop(kBlockSize, status);
                    eof_ = true;  // 将eof_设置为true, 终止文件的解析.
                    return kEof;

                    // 这个判断方式在边写边读的情况下是不正确的!
                    // } else if (buffer_.size() < kBlockSize) {
                    //     // 如果读到的数据小于kBlockSize, 也说明到了文件结尾.
                    //     eof_ = true;
                    // }
                } else if (buffer_.size() < kHeaderSize) {
                    // 要求: 至少要写一条完整的记录才可以边写边读
                    eof_ = true;
                }
                // 跳过后面的解析, 因为buffer_.size() < kHeaderSize时,
                // buffer是无法解析的.
                continue;
            } else {
                // Note that if buffer_ is non-empty, we have a truncated header
                // at the end of the file, which can be caused by the writer
                // crashing in the middle of writing the header. Instead of
                // considering this an error, just report EOF.
                buffer_.clear();
                return kEof;
            }
        }
        // // 边写边读的情况下要跨过空白的情况
        // // 注意: 读之后再往后挪空白的尾部!
        // if (static_cast<size_t>(0) < trailer && trailer < kHeaderSize) {
        //     // end_of_buffer_offset_ += trailer;
        //     buffer_.remove_prefix(trailer);
        //     // debug
        //     printf("move trailer: %ld\n", trailer);
        // }

        // Parse the header
        const char* header      = buffer_.data();
        const uint32_t a        = static_cast<uint32_t>(header[4]) & 0xff;
        const uint32_t b        = static_cast<uint32_t>(header[5]) & 0xff;
        const unsigned int type = header[6];
        const uint32_t length   = a | (b << 8);
        // 一个Block里放不下一条记录且没有到文件尾(EOF), 显然是BadRecord.
        if (kHeaderSize + length > buffer_.size()) {
            size_t drop_size = buffer_.size();
            buffer_.clear();
            if (!eof_) {
                ReportCorruption(drop_size, "bad record length");
                return kBadRecord;
            }
            // If the end of the file has been reached without reading |length|
            // bytes of payload, assume the writer died in the middle of writing
            // the record. Don't report a corruption.
            // 很有可能是写程序在写完header信息后还没来得及写data就异常退出了,
            // 这时候会返回kEof而不是kBadRecord.
            return kEof;
        }

        // 长度为0的记录但是类型是空白, 显然也是BadRecord.
        if (type == kZeroType && length == 0) {
            // Skip zero length record without reporting any drops since
            // such records are produced by the mmap based writing code in
            // env_posix.cc that preallocates file regions.
            buffer_.clear();
            return kBadRecord;
        }

        // header中存储的crc32值与实际读取出的记录的crc32值不同,
        // 显然也是BadRecord. Check crc
        if (checksum_) {
            uint32_t expected_crc = crc32c::Unmask(DecodeFixed32(header));
            uint32_t actual_crc   = crc32c::Value(header + 6, 1 + length);
            if (actual_crc != expected_crc) {
                // Drop the rest of the buffer since "length" itself may have
                // been corrupted and if we trust it, we could find some
                // fragment of a real log record that just happens to look
                // like a valid log record.
                size_t drop_size = buffer_.size();
                buffer_.clear();
                ReportCorruption(drop_size, "checksum mismatch");
                return kBadRecord;
            }
        }

        // buffer_的自偏移
        // 移除当前的record占用的缓冲区
        buffer_.remove_prefix(kHeaderSize + length);

        // 这样的记录也是BadRecord
        // Skip physical record that started before initial_offset_
        if (end_of_buffer_offset_ - buffer_.size() - kHeaderSize - length < initial_offset_) {
            result->clear();  // 注意: 不能清除buffer_!
            return kBadRecord;
        }

        // 取出记录中的数据字段
        *result = Slice(header + kHeaderSize, length);
        return type;
    }  // while
}

void BlockReader::ReportCorruption(uint64_t bytes, const char* reason) {
    ReportDrop(bytes, Status::Corruption(reason));
}

void BlockReader::ReportDrop(uint64_t bytes, const Status& reason) {
    if (reporter_ != nullptr && end_of_buffer_offset_ - buffer_.size() - bytes >= initial_offset_) {
        reporter_->Corruption(static_cast<size_t>(bytes), reason);
    }
}

}  // namespace logutil
