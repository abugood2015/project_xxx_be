// Author: Larry Meng
//
// 按块写入

#ifndef xxx_LOGUTIL_BLOCK_WRITER_H_
#define xxx_LOGUTIL_BLOCK_WRITER_H_

#include "logutil/block_format.h"
#include "logutil/writer.h"
#include "logutil/posix_file.h"

namespace logutil {

class BlockWriter : public Writer {
 public:
    // Create a writer that will append data to "*dest".
    // "*dest" must be initially empty. (文件是空的)
    // "*dest" must remain live while this Writer is in use.
    explicit BlockWriter(PosixFile* dest, bool auto_flush = true);

    // Create a writer that will append data to "*dest".
    // "*dest" must have initial length "dest_length". (文件数据的长度)
    // "*dest" must remain live while this Writer is in use.
    BlockWriter(PosixFile* dest, uint64_t dest_length, bool auto_flush = true);

    virtual ~BlockWriter();

    // 添加一条消息到文件
    Status AddRecord(const Slice& slice);

    // 预估一条消息最多会占用多大体积
    uint64_t EstimateMaxSize(const Slice& slice) const {
        return kHeaderSize + kBlockSize * (slice.size() / kPhysicalMaxSize) +
               (0 == slice.size() % kPhysicalMaxSize
                    ? 0
                    : (kHeaderSize + slice.size() % kPhysicalMaxSize));
    }

    // Returns the physical offset of the last record returned by AddRecord.
    uint64_t LastRecordOffset() { return last_record_start_offset_; }
    // 上条消息结束的偏移(TODO(larry): 单测)
    uint64_t LastRecordEndOffset() { return last_record_end_offset_; }

 private:
    // 禁止拷贝和赋值
    BlockWriter(const BlockWriter&);
    BlockWriter& operator=(const BlockWriter&);

    // 判断缓冲区保存的是不是完整的记录(可能多个)
    bool JudgeRecordsInBuffer(Slice* p_buffer);
    // 获取上个Block的内容
    Status ReadLastBlockBuffer(uint64_t offset, size_t n, Slice* result,
                               char* scratch);
    // 判断上个Block内容是否完整
    //  0: 完整
    // -1: 不完整
    // -2: 出错
    // `p_leftover`: 当不完整或者出错时保存要跳过的字节数.
    int JudgeLastBlockComplete(uint64_t initial_offset, int* p_leftover,
                               char* scratch);
    // 根据上次写入是否完整来决定是否跳过写入
    void MaybeSkipToInitialBlock(uint64_t initial_offset);

    // 将一条物理记录写入文件
    // 一条消息可能由多条物理记录组成
    Status EmitPhysicalRecord(RecordType type, const char* ptr, size_t length);

    PosixFile* dest_;   // 文件指针
    int block_offset_;  // Current offset in block(块内偏移)
    uint64_t last_record_start_offset_;  // 上条写入记录的起始偏移
    uint64_t last_record_end_offset_;    // 上条写入记录的结束偏移
    bool auto_flush_;                    // 是否自动刷应用层的缓存

    // crc32c values for all supported record types.  These are
    // pre-computed to reduce the overhead of computing the crc of the
    // record type stored in the header.
    uint32_t type_crc_[kMaxRecordType + 1];
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_BLOCK_WRITER_H_
