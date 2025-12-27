// Author: Larry Meng

#include "logutil/block_writer.h"

#include "logutil/coding.h"
#include "logutil/crc32c.h"

namespace logutil {

// 预先计算记录类型的crc32值
static void InitTypeCrc(uint32_t* type_crc) {
    for (int i = 0; i <= kMaxRecordType; i++) {
        char t      = static_cast<char>(i);
        type_crc[i] = crc32c::Value(&t, 1);
    }
}

BlockWriter::BlockWriter(PosixFile* dest, bool auto_flush)
    : dest_(dest)
    , block_offset_(0)
    , last_record_start_offset_(0)
    , last_record_end_offset_(0)
    , auto_flush_(auto_flush) {
    InitTypeCrc(type_crc_);
}

BlockWriter::BlockWriter(PosixFile* dest, uint64_t dest_length, bool auto_flush)
    : dest_(dest)
    , block_offset_(dest_length % kBlockSize)
    , last_record_start_offset_(dest_length)
    , last_record_end_offset_(dest_length)
    , auto_flush_(auto_flush) {
    InitTypeCrc(type_crc_);

    MaybeSkipToInitialBlock(dest_length);
}

BlockWriter::~BlockWriter() {}

Status BlockWriter::AddRecord(const Slice& slice) {
    const char* ptr = slice.data();
    size_t left     = slice.size();

    // 正常情况下:
    // 上条消息的结束偏移就是这条消息的开始偏移
    last_record_start_offset_ = last_record_end_offset_;

    // Fragment the record if necessary and emit it.  Note that if slice
    // is empty, we still want to iterate once to emit a single
    // zero-length record
    Status s;
    bool begin = true;
    do {
        const int leftover = kBlockSize - block_offset_;  // 块内剩余
        assert(leftover >= 0);
        // 当前块剩下的空间已经不足kHeaderSize字节
        if (leftover < kHeaderSize) {
            // Switch to a new block
            if (leftover > 0) {
                // Fill the trailer (literal below relies on kHeaderSize being
                // 7)
                static_assert(kHeaderSize == 7, "");
                // 填充空白
                dest_->Append(Slice("\x00\x00\x00\x00\x00\x00", leftover));
                // 每写一次偏移就增长
                last_record_end_offset_ += leftover;
                // 特殊情况就是: 当前的Block尾部有剩余但是不足放下头部!
                if (begin) {
                    last_record_start_offset_ = last_record_end_offset_;
                }
            }
            block_offset_ = 0;  // 切换到下个块
        }
        // 如果当前的Block尾部正好装得下头部:
        // 1) length == 0
        // 此时只写入一个物理记录, 且记录的类型为FULL.
        // 2) length > 0:
        // 此时会写入多个物理记录,
        // 且第一个记录的类型为FIRST(当前Block的最后一个Record).
        // 此时的消息偏移就是第一个物理记录的偏移, 以便读取.

        // Invariant: we never leave < kHeaderSize bytes in a block.
        // 确保块内至少有kHeaderSize个字节
        assert(kBlockSize - block_offset_ - kHeaderSize >= 0);

        // 当前块内去掉头部还剩余的长度
        const size_t avail = kBlockSize - block_offset_ - kHeaderSize;
        // 写入当前块的实际大小
        const size_t fragment_length = (left < avail) ? left : avail;

        RecordType type;
        const bool end = (left == fragment_length);
        if (begin && end) {  // 既是头也是尾
            type = kFullType;
        } else if (begin) {  // 是头是尾
            type = kFirstType;
        } else if (end) {  // 不是头但是尾
            type = kLastType;
        } else {  // 不是头也不是尾
            type = kMiddleType;
        }

        // 将一个记录写入文件
        s = EmitPhysicalRecord(type, ptr, fragment_length);
        // 移动指针
        ptr += fragment_length;
        left -= fragment_length;
        begin = false;
    } while (s.ok() && left > 0);  // 一直写入直到出错或者没有剩余为止
    return s;
}
////////////////////////////////////////////////////////////////////////////////
bool BlockWriter::JudgeRecordsInBuffer(Slice* p_buffer) {
    while (!(p_buffer->empty())) {
        // Parse the header
        const char* header      = p_buffer->data();
        const uint32_t a        = static_cast<uint32_t>(header[4]) & 0xff;
        const uint32_t b        = static_cast<uint32_t>(header[5]) & 0xff;
        const unsigned int type = header[6];
        const uint32_t length   = a | (b << 8);
        // buffer里放不下一条记录, 显然是BadRecord.
        if (kHeaderSize + length > p_buffer->size()) {
            return false;
        }
        // 长度为0的记录但是类型是preallocated, 显然也是BadRecord.
        // 正确的是FULL类型
        if (type == kZeroType && length == 0) {
            return false;
        }
        // header中存储的crc32值与实际读取出的记录的crc32值不同,
        // 显然也是BadRecord.
        {
            uint32_t expected_crc = crc32c::Unmask(DecodeFixed32(header));
            uint32_t actual_crc   = crc32c::Value(header + 6, 1 + length);
            if (actual_crc != expected_crc) {
                return false;
            }
        }

        // 移除当前的record占用的缓冲区
        p_buffer->remove_prefix(kHeaderSize + length);
    }
    return true;
}

Status BlockWriter::ReadLastBlockBuffer(uint64_t offset, size_t n,
                                        Slice* result, char* scratch) {
    // O_APPEND模式下lseek对读有效!
    Status s = dest_->SkipFirst(offset);
    if (!s.ok()) {
        return s;
    }

    s = dest_->SequentialRead(n, result, scratch);
    return s;
}

/**
 * 一个Block结构如下:
 * +--------+ <--- block_start_location
 * |        |
 * |        |
 * |        |
 * |        |
 * |        |
 * ~~~~~~~~~~ <--- initial_offset
 * |        |
 * |leftover|
 * |        |
 * +--------+
 */
int BlockWriter::JudgeLastBlockComplete(uint64_t initial_offset,
                                        int* p_leftover, char* scratch) {
    // 当前Block的偏移
    const size_t offset_in_block = initial_offset % kBlockSize;
    if (static_cast<size_t>(0) == offset_in_block) {  // 偏移是完整的Block
        return 0;
    }
    // 当前Block的开头
    uint64_t block_start_location = initial_offset - offset_in_block;
    // 当前Block剩余部分
    *p_leftover = kBlockSize - offset_in_block;
    // 需要判断当前Block前面写入的记录是否完整
    if (*p_leftover >= kHeaderSize) {
        Slice buffer;
        Status s = ReadLastBlockBuffer(block_start_location, offset_in_block,
                                       &buffer, scratch);
        int iret = -1;
        if (!s.ok()) {  // 不正常的出错
            iret = -2;
        } else if (JudgeRecordsInBuffer(&buffer)) {
            iret = 0;
        }
        return iret;
    }
    // 尾部装不下一个Head, 必然要跳到下个Block.
    return -1;
}

void BlockWriter::MaybeSkipToInitialBlock(uint64_t initial_offset) {
    // 判断上个Block内容是否完整
    int leftover;
    char* scratch = new char[kBlockSize];
    if (0 != JudgeLastBlockComplete(initial_offset, &leftover, scratch)) {
        // 因为O_APPEND模式下lseek对写没有效果,
        // 所以要写入一些空数据以便"跳过".
        memset(scratch, 0x00, leftover);
        dest_->Append(Slice(scratch, leftover));
        dest_->Flush();
        // 偏移也要适当的往后挪
        block_offset_ = 0;
        last_record_start_offset_ += leftover;
        last_record_end_offset_ += leftover;
    }
    delete[] scratch;
}

// 首先会生成一个record头部(4+2+1结构), 然后把payload追加到后面.
Status BlockWriter::EmitPhysicalRecord(RecordType type, const char* ptr,
                                       size_t length) {
    assert(length <= 0xffff);  // Must fit in two bytes
    assert(block_offset_ + kHeaderSize + length <= kBlockSize);

    // Format the header
    char buf[kHeaderSize];
    buf[4] = static_cast<char>(length & 0xff);  // 数据长度的低8字节
    buf[5] = static_cast<char>(length >> 8);    // 数据长度的高8字节
    buf[6] = static_cast<char>(type);

    // Compute the crc of the record type and the payload.
    uint32_t crc = crc32c::Extend(type_crc_[type], ptr, length);
    crc          = crc32c::Mask(crc);  // Adjust for storage
    EncodeFixed32(buf, crc);

    // Write the header and the payload
    Status s = dest_->Append(Slice(buf, kHeaderSize));
    // 每写一次偏移就增长
    last_record_end_offset_ += kHeaderSize;
    if (s.ok()) {
        s = dest_->Append(Slice(ptr, length));
        // 每写一次偏移就增长
        last_record_end_offset_ += length;
        if (auto_flush_ && s.ok()) {
            s = dest_->Flush();  // 将缓存写入文件
        }
    }
    block_offset_ += kHeaderSize + length;
    return s;
}

}  // namespace logutil
