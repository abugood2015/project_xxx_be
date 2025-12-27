// Author: Larry Meng
//
// 按块读取

#ifndef xxx_LOGUTIL_BLOCK_READER_H_
#define xxx_LOGUTIL_BLOCK_READER_H_

#include <string>

#include "logutil/block_format.h"
#include "logutil/reader.h"
#include "logutil/posix_file.h"

namespace logutil {

class BlockReader : public Reader {
 public:
    // Interface for reporting errors.
    class Reporter {
     public:
        virtual ~Reporter();

        // Some corruption was detected.  "size" is the approximate number
        // of bytes dropped due to the corruption.
        virtual void Corruption(size_t bytes, const Status& status) = 0;
    };

    // Create a reader that will return log records from "*file".
    // "*file" must remain live while this Reader is in use.
    //
    // If "reporter" is non-null, it is notified whenever some data is
    // dropped due to a detected corruption.  "*reporter" must remain
    // live while this Reader is in use.
    //
    // If "checksum" is true, verify checksums if available.
    //
    // The Reader will start reading at the first record located at physical
    // position >= initial_offset within the file.
    BlockReader(PosixFile* file, Reporter* reporter, bool checksum,
                uint64_t initial_offset);

    virtual ~BlockReader();

    // added @2019/06/30 by larry: 重置, 避免delete对象指针再创建对象.
    void Reset(uint64_t initial_offset);

    // Read the next record into *record.  Returns true if read
    // successfully, false if we hit end of the input.  May use
    // "*scratch" as temporary storage.  The contents filled in *record
    // will only be valid until the next mutating operation on this
    // reader or the next mutation to *scratch.
    // 文件结束返回false.
    // 注意: 当记录是个FULL类型时,
    // 参数`record`的内容是保存在内部缓冲区buffer_上的.
    // 所以, 参数`scratch`是不可靠的.
    // 也就是说, 调用完之后不应该读取scratch的内容!
    bool ReadRecord(Slice* record, std::string* scratch);

    // Returns the physical offset of the last record returned by ReadRecord.
    // Undefined before the first call to ReadRecord.
    uint64_t LastRecordOffset();
    // 上条消息结束的偏移
    uint64_t LastRecordEndOffset();

 private:
    // 禁止拷贝和赋值
    BlockReader(const BlockReader&);
    BlockReader& operator=(const BlockReader&);

    // Extend record types with the following special values
    enum {
        kEof = kMaxRecordType + 1,
        // Returned whenever we find an invalid physical record.
        // Currently there are three situations in which this happens:
        // * The record has an invalid CRC (ReadPhysicalRecord reports a drop)
        // * The record is a 0-length record (No drop is reported)
        // * The record is below constructor's initial_offset (No drop is
        // reported)
        kBadRecord = kMaxRecordType + 2
    };

    // Skips all blocks that are completely before "initial_offset_".
    //
    // Returns true on success. Handles reporting.
    bool SkipToInitialBlock();

    // Return type, or one of the preceding special values
    // 读取一条物理记录(一条消息可能由多条物理记录组成)
    unsigned int ReadPhysicalRecord(Slice* result);

    // Reports dropped bytes to the reporter.
    // buffer_ must be updated to remove the dropped bytes prior to invocation.
    void ReportCorruption(uint64_t bytes, const char* reason);
    void ReportDrop(uint64_t bytes, const Status& reason);

    PosixFile* const file_;
    Reporter* const reporter_;
    bool const checksum_;
    char* const backing_store_;
    Slice buffer_;  // 当前Block尚未解析的缓冲区
    bool eof_;      // Last Read() indicated EOF by returning < kBlockSize

    // Offset of the last record returned by ReadRecord.
    uint64_t last_record_offset_;
    uint64_t last_record_end_offset_;  // 上条写入记录的结束偏移
    // 当前块结尾在文件的偏移量
    // Offset of the first location past the end of buffer_.
    uint64_t end_of_buffer_offset_;

    // 开始查找的起始地址
    // Offset at which to start looking for the first record to return
    // uint64_t const initial_offset_;
    uint64_t initial_offset_;

    // 当给定initial_offset_ > 0的时候, 这个时候是需要跳过一些block的.
    // recyncing_就是在读取block的时候, 判断是否需要跳过这些block.
    // 1. 初始值为resyncing = initial_offset_ > 0
    //    当第一次读record的时候，就跳把这些block跳过。
    //    然后设置recyncing为false
    // 2. 第二次读的时候，直接无视resyncing_.
    // True if we are resynchronizing after a seek (initial_offset_ > 0). In
    // particular, a run of kMiddleType and kLastType records can be silently
    // skipped in this mode
    bool resyncing_;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_BLOCK_READER_H_
