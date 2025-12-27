// Author: Larry Meng
//
// 按固定长度读取

#ifndef xxx_LOGUTIL_FIXED_READER_H_
#define xxx_LOGUTIL_FIXED_READER_H_

#include <string>

#include "logutil/reader.h"
#include "logutil/posix_file.h"

namespace logutil {

template <typename T, int ITEM_SIZE>
class FixedReader : public Reader {
 public:
    // Create a reader that will return log records from "*file".
    // "*file" must remain live while this Reader is in use.
    //
    // The Reader will start reading at the first record located at physical
    // position >= initial_offset within the file.
    FixedReader(PosixFile* file, uint64_t initial_offset);

    virtual ~FixedReader() { delete[] backing_store_; }

    // Read the next record into *record.  Returns true if read
    // successfully, false if we hit end of the input.  May use
    // "*scratch" as temporary storage.  The contents filled in *record
    // will only be valid until the next mutating operation on this
    // reader or the next mutation to *scratch.
    // 文件结束返回false.
    bool ReadRecord(Slice* record, std::string* scratch);

    // Returns the physical offset of the last record returned by ReadRecord.
    //
    // Undefined before the first call to ReadRecord.
    uint64_t LastRecordOffset() { return last_record_offset_; }
    // 上条消息结束的偏移
    uint64_t LastRecordEndOffset() { return last_record_offset_ + ITEM_SIZE; }

 private:
    // 禁止拷贝和赋值
    FixedReader(const FixedReader&);
    FixedReader& operator=(const FixedReader&);

    // Skips all blocks that are completely before "initial_offset_".
    //
    // Returns true on success.
    bool SkipToInitialBlock();

    // 读取下一条记录
    // return true: 成功读取下条消息
    // false: 文件结束或者读取失败
    bool ReadNextRecord(Slice* result);

    // 预先读取一定数目在缓冲区
    static const int kNumOfItemInBlock = 1000;

    PosixFile* const file_;
    char* const backing_store_;
    Slice buffer_;  // 当前Block尚未解析的缓冲区
    bool eof_;      // Last Read() indicated EOF by returning < ITEM_SIZE

    // Offset of the last record returned by ReadRecord.
    uint64_t last_record_offset_;
    // 当前块结尾在文件的偏移量
    // Offset of the first location past the end of buffer_.
    uint64_t end_of_buffer_offset_;

    // 开始查找的起始地址
    // Offset at which to start looking for the first record to return
    uint64_t const initial_offset_;
};

template <typename T, int ITEM_SIZE>
FixedReader<T, ITEM_SIZE>::FixedReader(PosixFile* file, uint64_t initial_offset)
    : file_(file)
    , backing_store_(new char[kNumOfItemInBlock * ITEM_SIZE])
    , buffer_()
    , eof_(false)
    , last_record_offset_(0)
    , end_of_buffer_offset_(0)
    , initial_offset_(initial_offset) {
    SkipToInitialBlock();
}

template <typename T, int ITEM_SIZE>
bool FixedReader<T, ITEM_SIZE>::ReadRecord(Slice* record,
                                           std::string* scratch) {
    // 放在构造函数
    // if (last_record_offset_ < initial_offset_) {
    //     if (!SkipToInitialBlock()) {
    //         return false;
    //     }
    // }

    // scratch->clear();
    // record->clear();

    Slice fragment;
    bool bret = ReadNextRecord(&fragment);
    if (!bret) {
        return false;
    }

    last_record_offset_ = end_of_buffer_offset_ - buffer_.size() - ITEM_SIZE;
    // scratch->append(fragment.data(), fragment.size());
    // *record = Slice(*scratch);
    scratch->clear();
    *record = fragment;

    return true;
}

template <typename T, int ITEM_SIZE>
bool FixedReader<T, ITEM_SIZE>::SkipToInitialBlock() {
    // 往后挪:
    // const size_t offset_in_item = initial_offset_ % ITEM_SIZE;
    // // ITEM_SIZE的整数倍
    // uint64_t item_start_location = initial_offset_ - offset_in_item;
    // if (0 != offset_in_item) {  // 跳到下一个item
    //     item_start_location += ITEM_SIZE;
    // }
    // end_of_buffer_offset_ = item_start_location;

    // // Skip to start of first block that can contain the initial record
    // if (item_start_location > 0) {
    //     Status skip_status = file_->Skip(item_start_location);
    //     if (!skip_status.ok()) {
    //         return false;
    //     }
    // }

    // 往前挪吧:
    // ITEM_SIZE的整数倍
    uint64_t item_start_location =
        initial_offset_ - initial_offset_ % ITEM_SIZE;
    end_of_buffer_offset_ = item_start_location;
    if (item_start_location > 0) {
        Status skip_status = file_->SkipFirst(item_start_location);
        if (!skip_status.ok()) {
            return false;
        }
    }

    return true;
}

template <typename T, int ITEM_SIZE>
bool FixedReader<T, ITEM_SIZE>::ReadNextRecord(Slice* result) {
    while (true) {
        // 两种情况下该条件成立:
        // 1.第一次read
        // 2.上次read把buffer读完
        if (buffer_.size() < ITEM_SIZE) {
            if (!eof_) {  // 之前没有读到文件的末尾或没有出错
                // 清空buffer_, 存储下一个Block.
                buffer_.clear();
                Status status = file_->SequentialRead(
                    kNumOfItemInBlock * ITEM_SIZE, &buffer_, backing_store_);
                // 当前Block结束位置的偏移
                end_of_buffer_offset_ += buffer_.size();

                if (!status.ok()) {  // 读取失败
                    buffer_.clear();
                    eof_ = true;  // 将eof_设置为true, 终止文件的解析.
                    return false;
                } else if (buffer_.size() < ITEM_SIZE) {
                    // 要求: 至少要写一条完整的记录才可以边写边读
                    eof_ = true;
                }
                // 跳过后面的解析, 因为buffer_.size() < ITEM_SIZE时,
                // buffer是无法解析的.
                continue;
            } else {  // 上次读取已经结束
                // Note that if buffer_ is non-empty, we have a truncated data
                // at the end of the file, which can be caused by the writer
                // crashing in the middle of writing the header. Instead of
                // considering this an error, just report EOF.
                buffer_.clear();
                return false;
            }
        }  //  buffer_.size() < ITEM_SIZE

        // buffer_的自偏移:  移除当前的item占用的缓冲区
        const char* header = buffer_.data();
        buffer_.remove_prefix(ITEM_SIZE);

        // 向前挪了, 所以下面的判断是错误的.
        // // Skip physical item that started before initial_offset_
        // if (end_of_buffer_offset_ - buffer_.size() - ITEM_SIZE <
        //     initial_offset_) {
        //     result->clear();  // 注意: 不能清除buffer_!
        //     continue;         // 下条item
        // }

        // 取出item
        *result = Slice(header, ITEM_SIZE);
        return true;
    }  // while
}

}  // namespace logutil

#endif  // xxx_LOGUTIL_FIXED_READER_H_
