// Author: Larry Meng
//
// 按固定长度写入

#ifndef xxx_LOGUTIL_FIXED_WRITER_H_
#define xxx_LOGUTIL_FIXED_WRITER_H_

#include "logutil/writer.h"
#include "logutil/posix_file.h"

namespace logutil {

template <typename T, int ITEM_SIZE>
class FixedWriter : public Writer {
 public:
    // Create a writer that will append data to "*dest".
    // "*dest" must be initially empty. (文件是空的)
    // "*dest" must remain live while this Writer is in use.
    explicit FixedWriter(PosixFile* dest, bool auto_flush = true);

    // Create a writer that will append data to "*dest".
    // "*dest" must have initial length "dest_length". (文件数据的长度)
    // "*dest" must remain live while this Writer is in use.
    FixedWriter(PosixFile* dest, uint64_t dest_length, bool auto_flush = true);

    virtual ~FixedWriter() {}

    // 添加一条消息到文件
    Status AddRecord(const Slice& slice);

    // 预估一条消息最多会占用多大体积
    uint64_t EstimateMaxSize(const Slice& slice) const { return ITEM_SIZE; }

    // Returns the physical offset of the last record returned by AddRecord.
    uint64_t LastRecordOffset() { return last_record_start_offset_; }
    // 上条消息结束的偏移
    uint64_t LastRecordEndOffset() { return last_record_end_offset_; }

 private:
    // 禁止拷贝和赋值
    FixedWriter(const FixedWriter&);
    FixedWriter& operator=(const FixedWriter&);

    PosixFile* dest_;                    // 文件指针
    uint64_t last_record_start_offset_;  // 上条写入记录的起始偏移
    uint64_t last_record_end_offset_;    // 上条写入记录的结束偏移
    bool auto_flush_;                    // 是否自动刷应用层的缓存
};

template <typename T, int ITEM_SIZE>
FixedWriter<T, ITEM_SIZE>::FixedWriter(PosixFile* dest, bool auto_flush)
    : dest_(dest)
    , last_record_start_offset_(0)
    , last_record_end_offset_(0)
    , auto_flush_(auto_flush) {}

template <typename T, int ITEM_SIZE>
FixedWriter<T, ITEM_SIZE>::FixedWriter(PosixFile* dest, uint64_t dest_length,
                                       bool auto_flush)
    : dest_(dest)
    , last_record_start_offset_(dest_length)
    , last_record_end_offset_(dest_length)
    , auto_flush_(auto_flush) {
    // 偏移不是完整的Item
    if (0 != (dest_length % ITEM_SIZE)) {
        uint64_t offset = dest_length - dest_length % ITEM_SIZE;
        // 指向当前item的开头
        dest_->SkipFirst(offset);
        // 偏移也要适当的往前挪
        last_record_start_offset_ = offset;
        last_record_end_offset_   = offset;
    }
}

template <typename T, int ITEM_SIZE>
Status FixedWriter<T, ITEM_SIZE>::AddRecord(const Slice& slice) {
    // 上条消息的结束偏移就是这条消息的开始偏移
    last_record_start_offset_ = last_record_end_offset_;

    // Status s = dest_->Append(slice);
    Status s = dest_->Append(Slice(slice.data(), ITEM_SIZE));
    if (s.ok()) {
        last_record_end_offset_ += ITEM_SIZE;
        if (auto_flush_) {
            s = dest_->Flush();  // 将缓存写入文件
        }
    }
    return s;
}

}  // namespace logutil

#endif  // xxx_LOGUTIL_FIXED_WRITER_H_
