// Author: Larry Meng

#include <logutil/block_writer.h>
#include <logutil/block_reader.h>
#include <logutil/posix_file.h>

#include "env.h"
#include "testharness.h"

namespace logutil {

// 构建长度为n的字符串, 字符串由`partial_string`组成.
// Construct a string of the specified length made out of the supplied
// partial string.
static std::string BigString(const std::string& partial_string, size_t n) {
    std::string result;
    while (result.size() < n) {
        result.append(partial_string);
    }
    result.resize(n);
    return result;
}

// Construct a string from a number
static std::string NumberString(int n) {
    char buf[50];
    snprintf(buf, sizeof(buf), "%d.", n);
    return std::string(buf);
}

// Return a skewed potentially long string
static std::string RandomSkewedString(int i, test::Random* rnd) {
    return BigString(NumberString(i), rnd->Skewed(17));
}

class LogTest {
 public:
    LogTest() {
        // 目标文件
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        test_file_name_ = test_dir + "/block_file.dat";
        // 先删除文件
        PosixFile::DeleteFile(test_file_name_);
        ASSERT_TRUE(!PosixFile::FileExists(test_file_name_));
        {
            int fd;
            ASSERT_OK(PosixFile::TruncOpen(test_file_name_, &fd));
            dest_   = new PosixFile(test_file_name_, fd);
            writer_ = new BlockWriter(dest_);
        }
        {
            int fd;
            ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
            source_ = new PosixFile(test_file_name_, fd);
            reader_ = new BlockReader(source_, &report_, true /*checksum*/,
                                      0 /*initial_offset*/);
        }
    }

    ~LogTest() {
        delete dest_;
        delete writer_;

        delete source_;
        delete reader_;
    }

    // 重新打开然后追加写
    void ReopenForAppend() {
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }

        int fd;
        ASSERT_OK(PosixFile::AppendOpen(test_file_name_, &fd));
        dest_ = new PosixFile(test_file_name_, fd);
        writer_ =
            new BlockWriter(dest_, PosixFile::GetFileSize(test_file_name_));
    }
    // 重新以手动Flush的方式打开
    void ReopenForManually() {
        dest_->Close();
        delete dest_;
        delete writer_;

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(test_file_name_, &fd));
        dest_   = new PosixFile(test_file_name_, fd);
        writer_ = new BlockWriter(dest_, false /* auto_flush*/);
    }

    // 写入一条消息
    void Write(const std::string& msg) { writer_->AddRecord(Slice(msg)); }

    size_t WrittenBytes() const {
        return PosixFile::GetFileSize(test_file_name_);
    }

    // 读出一条消息
    std::string Read() {
        std::string scratch;
        Slice record;
        if (reader_->ReadRecord(&record, &scratch)) {
            return record.ToString();
        } else {
            return "EOF";
        }
    }

    // void IncrementByte(int offset, int delta) {
    //     dest_.contents_[offset] += delta;
    // }

    // void SetByte(int offset, char new_byte) {
    //     dest_.contents_[offset] = new_byte;
    // }

    // void ShrinkSize(int bytes) {
    //     dest_.contents_.resize(dest_.contents_.size() - bytes);
    // }

    // void FixChecksum(int header_offset, int len) {
    //     // Compute crc of type/len/data
    //     uint32_t crc =
    //         crc32c::Value(&dest_.contents_[header_offset + 6], 1 + len);
    //     crc = crc32c::Mask(crc);
    //     EncodeFixed32(&dest_.contents_[header_offset], crc);
    // }

    // void ForceError() { source_.force_error_ = true; }

    size_t DroppedBytes() const { return report_.dropped_bytes_; }

    std::string ReportMessage() const { return report_.message_; }

    // Returns OK iff recorded error message contains "msg"
    std::string MatchError(const std::string& msg) const {
        if (report_.message_.find(msg) == std::string::npos) {
            return report_.message_;
        } else {
            return "OK";
        }
    }

    // 事先写入n个消息
    void WriteInitialOffsetLog() {
        for (int i = 0; i < num_initial_offset_records_; i++) {
            std::string record(initial_offset_record_sizes_[i],
                               static_cast<char>('a' + i));
            Write(record);
        }
    }

    // 从指定的偏移读消息
    void StartReadingAt(uint64_t initial_offset) {
        // delete reader_;
        // reader_ =
        //     new Reader(&source_, &report_, true /*checksum*/,
        //     initial_offset);

        source_->Close();
        delete source_;
        delete reader_;
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
        source_ = new PosixFile(test_file_name_, fd);
        reader_ = new BlockReader(source_, &report_, true /*checksum*/,
                                  initial_offset);
    }

    // 读偏移超过文件末尾
    void CheckOffsetPastEndReturnsNoRecords(uint64_t offset_past_end) {
        WriteInitialOffsetLog();

        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
        PosixFile tmp_source(test_file_name_, fd);
        BlockReader* offset_reader =
            new BlockReader(&tmp_source, &report_, true /*checksum*/,
                            WrittenBytes() + offset_past_end);

        Slice record;
        std::string scratch;
        // 返回false就对了
        ASSERT_TRUE(!offset_reader->ReadRecord(&record, &scratch));
        delete offset_reader;
    }

    // 检查读取最初写入的消息是否正确
    void CheckInitialOffsetRecord(uint64_t initial_offset,
                                  int expected_record_offset) {
        WriteInitialOffsetLog();

        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
        PosixFile tmp_source(test_file_name_, fd);
        BlockReader* offset_reader = new BlockReader(
            &tmp_source, &report_, true /*checksum*/, initial_offset);

        // Read all records from expected_record_offset through the last one.
        ASSERT_LT(expected_record_offset, num_initial_offset_records_);
        for (; expected_record_offset < num_initial_offset_records_;
             ++expected_record_offset) {
            Slice record;
            std::string scratch;
            // 判断读取消息是否成功
            ASSERT_TRUE(offset_reader->ReadRecord(&record, &scratch));
            // 判断读取到的消息长度是否正确
            ASSERT_EQ(initial_offset_record_sizes_[expected_record_offset],
                      record.size());
            // 判断消息在文件的偏移是否正确
            ASSERT_EQ(
                initial_offset_last_record_offsets_[expected_record_offset],
                offset_reader->LastRecordOffset());
            // 判断消息开头是否正确
            ASSERT_EQ((char)('a' + expected_record_offset), record.data()[0]);
        }
        delete offset_reader;
    }
    void CheckInitialOffsetRecord_ReadAfterWrite() {
        for (int i = 0; i < num_initial_offset_records_; i++) {
            std::string w_record(initial_offset_record_sizes_[i],
                                 static_cast<char>('a' + i));
            Write(w_record);

            Slice record;
            std::string scratch;
            // 判断读取消息是否成功
            ASSERT_TRUE(reader_->ReadRecord(&record, &scratch));
            // 判断读取到的消息长度是否正确
            ASSERT_EQ(initial_offset_record_sizes_[i], record.size());
            // 判断消息开头是否正确
            ASSERT_EQ((char)('a' + i), record.data()[0]);
            // 判断消息在文件的偏移是否正确
            ASSERT_EQ(initial_offset_last_record_offsets_[i],
                      reader_->LastRecordOffset());
        }
    }

    // 检查写入的offset
    void CheckWriteOffset() {
        for (int i = 0; i < num_initial_offset_records_; i++) {
            std::string record(initial_offset_record_sizes_[i],
                               static_cast<char>('a' + i));
            writer_->AddRecord(Slice(record));
            ASSERT_EQ(initial_offset_last_record_offsets_[i],
                      writer_->LastRecordOffset());
        }
    }

    // 检查带有尾部写入的offset
    void CheckWriteOffsetWithTail(bool b_enough) {
        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        // 尾部不足7字节
        if (!b_enough) {
            uint64_t expected_offset[] = {
                0,                              /*R1*/
                kHeaderSize + kLen,             /*R2*/
                2 * (kHeaderSize + kLen),       /*R3*/
                kBlockSize,                     /*R4*/
                kBlockSize + kHeaderSize + kLen /*R5*/
            };
            // R1: 10000
            Write(BigString("medium.r1", kLen));
            // R2: 10000
            Write(BigString("medium.r2", kLen));
            // R3: 后面的尾部不足7(kHeaderSize)字节.
            const int kR3Len =
                kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 6;
            Write(BigString("medium.r3", kR3Len));
            ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
            // R4: 与R3不是同一个消息
            Write(BigString("medium.r4", kLen));
            ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
            // R5: 与R4不是同一个消息
            Write(BigString("medium.r5", kLen));
            ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());

            // 从R2开始读
            {
                StartReadingAt(expected_offset[R2]);
                ASSERT_EQ(BigString("medium.r2", kLen), Read());
                ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R3开始读
            {
                StartReadingAt(expected_offset[R3]);
                ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R4开始读
            {
                StartReadingAt(expected_offset[R4]);
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R5开始读
            {
                StartReadingAt(expected_offset[R5]);
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
        } else {  // 尾部正好7字节
            uint64_t expected_offset[] = {
                0,                              /*R1*/
                kHeaderSize + kLen,             /*R2*/
                2 * (kHeaderSize + kLen),       /*R3*/
                kBlockSize - kHeaderSize,       /*R4*/
                kBlockSize + kHeaderSize + kLen /*R5*/
            };
            // R1: 10000
            Write(BigString("medium.r1", kLen));
            // R2: 10000
            Write(BigString("medium.r2", kLen));
            // R3: 后面的尾部==7(kHeaderSize)字节.
            const int kR3Len =
                kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 7;
            Write(BigString("medium.r3", kR3Len));
            ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
            // R4: 与R3不是同一个消息
            Write(BigString("medium.r4", kLen));
            ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
            // R5: 与R4不是同一个消息
            Write(BigString("medium.r5", kLen));
            ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());

            // 从R2开始读
            {
                StartReadingAt(expected_offset[R2]);
                ASSERT_EQ(BigString("medium.r2", kLen), Read());
                ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R3开始读
            {
                StartReadingAt(expected_offset[R3]);
                ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R4开始读
            {
                StartReadingAt(expected_offset[R4]);
                ASSERT_EQ(BigString("medium.r4", kLen), Read());
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
            // 从R5开始读
            {
                StartReadingAt(expected_offset[R5]);
                ASSERT_EQ(BigString("medium.r5", kLen), Read());
                ASSERT_EQ("EOF", Read());
            }
        }  // else
    }
    void CheckWriteOffsetWithTail_ReadAfterWrite(bool b_enough) {
        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        // 尾部不足7字节
        if (!b_enough) {
            uint64_t expected_offset[] = {
                0,                              /*R1*/
                kHeaderSize + kLen,             /*R2*/
                2 * (kHeaderSize + kLen),       /*R3*/
                kBlockSize,                     /*R4*/
                kBlockSize + kHeaderSize + kLen /*R5*/
            };
            // R1: 10000
            Write(BigString("medium.r1", kLen));
            // R2: 10000
            Write(BigString("medium.r2", kLen));
            // // StartReadingAt(expected_offset[R2]);  // 从R2开始读
            // StartReadingAt(expected_offset[R2] - 1);  // 从R2开始读
            // ASSERT_EQ(BigString("medium.r2", kLen), Read());
            // R3: 后面的尾部不足7(kHeaderSize)字节.
            const int kR3Len =
                kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 6;
            Write(BigString("medium.r3", kR3Len));
            ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
            // // StartReadingAt(expected_offset[R3]);  // 从R3开始读
            // StartReadingAt(expected_offset[R3] - 1);  // 从R3开始读
            // ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
            // R4: 与R3不是同一个消息
            Write(BigString("medium.r4", kLen));
            ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
            // // StartReadingAt(expected_offset[R4]);  // 从R4开始读
            // StartReadingAt(expected_offset[R4] - 1);  // 从R4开始读
            // ASSERT_EQ(BigString("medium.r4", kLen), Read());
            // R5: 与R4不是同一个消息
            Write(BigString("medium.r5", kLen));
            ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());
            StartReadingAt(expected_offset[R5]);  // 从R5开始读
            ASSERT_EQ(BigString("medium.r5", kLen), Read());
            ASSERT_EQ("EOF", Read());
        } else {  // 尾部正好7字节
            uint64_t expected_offset[] = {
                0,                              /*R1*/
                kHeaderSize + kLen,             /*R2*/
                2 * (kHeaderSize + kLen),       /*R3*/
                kBlockSize - kHeaderSize,       /*R4*/
                kBlockSize + kHeaderSize + kLen /*R5*/
            };
            // R1: 10000
            Write(BigString("medium.r1", kLen));
            // R2: 10000
            Write(BigString("medium.r2", kLen));
            // // StartReadingAt(expected_offset[R2]);  // 从R2开始读
            // StartReadingAt(expected_offset[R2] - 1);  // 从R2开始读
            // ASSERT_EQ(BigString("medium.r2", kLen), Read());
            // R3: 后面的尾部==7(kHeaderSize)字节.
            const int kR3Len =
                kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 7;
            Write(BigString("medium.r3", kR3Len));
            ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
            // // StartReadingAt(expected_offset[R3]);  // 从R3开始读
            // StartReadingAt(expected_offset[R3] - 1);  // 从R3开始读
            // ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
            // R4: 与R3不是同一个消息
            Write(BigString("medium.r4", kLen));
            ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
            StartReadingAt(expected_offset[R4]);  // 从R4开始读
            ASSERT_EQ(BigString("medium.r4", kLen), Read());
            // R5: 与R4不是同一个消息
            Write(BigString("medium.r5", kLen));
            ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());
            ASSERT_EQ(BigString("medium.r5", kLen), Read());
            ASSERT_EQ("EOF", Read());
        }  // else
    }

    // 场景1: 尾部比较长
    void CheckAppendWriteOffset1() {
        const int kInitialLen = 371;
        Write(BigString("xxx", kInitialLen - kHeaderSize));
        ReopenForAppend();

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            kInitialLen,                            /*R1*/
            kInitialLen + kHeaderSize + kLen,       /*R2*/
            kInitialLen + 2 * (kHeaderSize + kLen), /*R3*/
            kBlockSize + kHeaderSize + kLen,        /*R4*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());
        // R3: 横跨2个Block
        const int kR3Len = (kBlockSize - kInitialLen -
                            2 * (kHeaderSize + kLen) - kHeaderSize) +
                           kLen;
        Write(BigString("medium.r3", kR3Len));
        ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
        // R4: 位于第二个Block
        Write(BigString("medium.r4", kLen));
        ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());

        // 读
        {
            StartReadingAt(expected_offset[R1]);
            ASSERT_EQ(BigString("medium.r1", kLen), Read());
            ASSERT_EQ(BigString("medium.r2", kLen), Read());
            ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
            ASSERT_EQ(BigString("medium.r4", kLen), Read());
            ASSERT_EQ("EOF", Read());
        }
    }
    // 场景2: 尾部==7
    void CheckAppendWriteOffset2() {
        const int kInitialLen = kBlockSize - kHeaderSize;
        Write(BigString("xxx", kInitialLen - kHeaderSize));
        ReopenForAppend();

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            kBlockSize - kHeaderSize,        /*R1*/
            kBlockSize + kHeaderSize + kLen, /*R2*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());

        // 读
        {
            StartReadingAt(expected_offset[R1]);
            ASSERT_EQ(BigString("medium.r1", kLen), Read());
            ASSERT_EQ(BigString("medium.r2", kLen), Read());
            ASSERT_EQ("EOF", Read());
        }
    }
    // 场景3: 尾部<7
    void CheckAppendWriteOffset3() {
        const int kInitialLen = kBlockSize - kHeaderSize + 1;
        Write(BigString("xxx", kInitialLen - kHeaderSize));
        ReopenForAppend();

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
        };

        uint64_t expected_offset[] = {
            kBlockSize,                      /*R1*/
            kBlockSize + kHeaderSize + kLen, /*R2*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());

        // 读
        {
            StartReadingAt(expected_offset[R1]);
            ASSERT_EQ(BigString("medium.r1", kLen), Read());
            ASSERT_EQ(BigString("medium.r2", kLen), Read());
            ASSERT_EQ("EOF", Read());
        }
    }
    // 场景4: Append多个Block
    void CheckAppendWriteOffset4() {
        // 3个Block + 第4个Block的部分
        const int kMagic = 371;
        const int kInitialLen =
            3 * (kBlockSize - kHeaderSize) + kMagic - kHeaderSize;
        Write(BigString("xxx", kInitialLen));
        ReopenForAppend();

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
        };

        uint64_t expected_offset[] = {
            3 * kBlockSize + kMagic,                      /*R1*/
            3 * kBlockSize + kMagic + kHeaderSize + kLen, /*R2*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());

        // 读
        {
            StartReadingAt(expected_offset[R1]);
            ASSERT_EQ(BigString("medium.r1", kLen), Read());
            ASSERT_EQ(BigString("medium.r2", kLen), Read());
            ASSERT_EQ("EOF", Read());
        }
    }

    void CheckManuallyWriteOffset() {
        ReopenForManually();
        for (int i = 0; i < num_initial_offset_records_; i++) {
            std::string record(initial_offset_record_sizes_[i],
                               static_cast<char>('a' + i));
            writer_->AddRecord(Slice(record));
            // 一条一条地: 手动刷缓存
            dest_->Flush();
            ASSERT_EQ(initial_offset_last_record_offsets_[i],
                      writer_->LastRecordOffset());
            // 读取
            {
                Slice record;
                std::string scratch;
                // 判断读取消息是否成功
                ASSERT_TRUE(reader_->ReadRecord(&record, &scratch));
                // 判断读取到的消息长度是否正确
                ASSERT_EQ(initial_offset_record_sizes_[i], record.size());
                // 判断消息在文件的偏移是否正确
                ASSERT_EQ(initial_offset_last_record_offsets_[i],
                          reader_->LastRecordOffset());
                // 判断消息内容是否正确
                ASSERT_EQ((char)('a' + i), record.data()[0]);
            }
        }

        // 先删除文件
        PosixFile::DeleteFile(test_file_name_);
        ASSERT_TRUE(!PosixFile::FileExists(test_file_name_));

        // 重新打开
        ReopenForManually();
        // 写入
        for (int i = 0; i < num_initial_offset_records_; i++) {
            std::string record(initial_offset_record_sizes_[i],
                               static_cast<char>('a' + i));
            writer_->AddRecord(Slice(record));
            ASSERT_EQ(initial_offset_last_record_offsets_[i],
                      writer_->LastRecordOffset());
        }
        // 最后: 手动刷缓存
        dest_->Flush();
        // 读文件
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
        PosixFile tmp_source(test_file_name_, fd);
        BlockReader* offset_reader =
            new BlockReader(&tmp_source, &report_, true /*checksum*/, 0);

        for (int idx = 0; idx < num_initial_offset_records_; ++idx) {
            Slice record;
            std::string scratch;
            // 判断读取消息是否成功
            ASSERT_TRUE(offset_reader->ReadRecord(&record, &scratch));
            // 判断读取到的消息长度是否正确
            ASSERT_EQ(initial_offset_record_sizes_[idx], record.size());
            // 判断消息在文件的偏移是否正确
            ASSERT_EQ(initial_offset_last_record_offsets_[idx],
                      offset_reader->LastRecordOffset());
            // 判断消息内容是否正确
            ASSERT_EQ((char)('a' + idx), record.data()[0]);
        }
        delete offset_reader;
    }

    // 场景1: 尾部比较长
    void CheckManuallyWriteOffset1() {
        ReopenForManually();  // 截断文件

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            0,                        /*R1*/
            kHeaderSize + kLen,       /*R2*/
            2 * (kHeaderSize + kLen), /*R3*/
        };

        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // 手动刷缓存
        dest_->Flush();
        // 读
        ASSERT_EQ(BigString("medium.r1", kLen), Read());

        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());
        // 手动刷缓存
        dest_->Flush();
        // R3: 10000
        Write(BigString("medium.r3", kLen));
        ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
        // 手动刷缓存
        dest_->Flush();
        // 读
        ASSERT_EQ(BigString("medium.r2", kLen), Read());
        ASSERT_EQ(BigString("medium.r3", kLen), Read());
        ASSERT_EQ("EOF", Read());
    }
    // 场景2: 尾部==7
    void CheckManuallyWriteOffset2() {
        ReopenForManually();  // 截断文件

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            0,                              /*R1*/
            kHeaderSize + kLen,             /*R2*/
            2 * (kHeaderSize + kLen),       /*R3*/
            kBlockSize - kHeaderSize,       /*R4*/
            kBlockSize + kHeaderSize + kLen /*R5*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r1", kLen), Read());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r2", kLen), Read());
        // R3: 后面的尾部==7(kHeaderSize)字节.
        const int kR3Len =
            kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 7;
        Write(BigString("medium.r3", kR3Len));
        ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
        // R4: 与R3不是同一个消息
        Write(BigString("medium.r4", kLen));
        ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r4", kLen), Read());
        // R5: 与R4不是同一个消息
        Write(BigString("medium.r5", kLen));
        ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r5", kLen), Read());
    }
    // 场景3: 尾部<7
    void CheckManuallyWriteOffset3() {
        ReopenForManually();  // 截断文件

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            0,                              /*R1*/
            kHeaderSize + kLen,             /*R2*/
            2 * (kHeaderSize + kLen),       /*R3*/
            kBlockSize,                     /*R4*/
            kBlockSize + kHeaderSize + kLen /*R5*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r1", kLen), Read());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r2", kLen), Read());
        // R3: 后面的尾部<7(kHeaderSize)字节.
        const int kR3Len =
            kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize - 6;
        Write(BigString("medium.r3", kR3Len));
        ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
        // R4: 与R3不是同一个消息
        Write(BigString("medium.r4", kLen));
        ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r4", kLen), Read());
        // R5: 与R4不是同一个消息
        Write(BigString("medium.r5", kLen));
        ASSERT_EQ(expected_offset[R5], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r5", kLen), Read());
    }
    // 场景4: 中间消息横跨多个Block
    void CheckManuallyWriteOffset4() {
        ReopenForManually();  // 截断文件

        const int kLen = 10000;
        enum {
            R1 = 0,
            R2 = 1,
            R3 = 2,
            R4 = 3,
            R5 = 4,
        };

        uint64_t expected_offset[] = {
            0,                                   /*R1*/
            kHeaderSize + kLen,                  /*R2*/
            2 * (kHeaderSize + kLen),            /*R3*/
            3 * kBlockSize + kHeaderSize + kLen, /*R4*/
        };
        // R1: 10000
        Write(BigString("medium.r1", kLen));
        ASSERT_EQ(expected_offset[R1], writer_->LastRecordOffset());
        // R2: 10000
        Write(BigString("medium.r2", kLen));
        ASSERT_EQ(expected_offset[R2], writer_->LastRecordOffset());
        dest_->Flush();
        ASSERT_EQ(BigString("medium.r1", kLen), Read());
        ASSERT_EQ(BigString("medium.r2", kLen), Read());
        // R3: 多个Block
        const int kR3Len =
            (kBlockSize - 2 * (kHeaderSize + kLen) - kHeaderSize) +
            2 * (kBlockSize - kHeaderSize) + kLen;
        Write(BigString("medium.r3", kR3Len));
        ASSERT_EQ(expected_offset[R3], writer_->LastRecordOffset());
        // R4: 与R3不是同一个消息
        Write(BigString("medium.r4", kLen));
        ASSERT_EQ(expected_offset[R4], writer_->LastRecordOffset());

        dest_->Flush();
        ASSERT_EQ(BigString("medium.r3", kR3Len), Read());
        ASSERT_EQ(BigString("medium.r4", kLen), Read());
    }

    void CheckEndOffset() {
        const int kNum = num_initial_offset_records_;
        uint64_t end_offset[kNum];
        for (int idx = 0; idx < kNum - 2; ++idx) {
            end_offset[idx] = initial_offset_last_record_offsets_[idx + 1];
        }
        end_offset[kNum - 2] = 3 * kBlockSize - 2;
        end_offset[kNum - 1] = 4 * kBlockSize;

        for (int i = 0; i < kNum; i++) {
            std::string record(initial_offset_record_sizes_[i],
                               static_cast<char>('a' + i));
            writer_->AddRecord(Slice(record));
            ASSERT_EQ(end_offset[i], writer_->LastRecordEndOffset());

            // 读
            Slice rr;
            std::string scratch;
            ASSERT_TRUE(reader_->ReadRecord(&rr, &scratch));
            ASSERT_EQ(end_offset[i], reader_->LastRecordEndOffset());
        }
    }

    //  private:
 protected:
    class ReportCollector : public BlockReader::Reporter {
     public:
        ReportCollector() : dropped_bytes_(0) {}
        virtual void Corruption(size_t bytes, const Status& status) {
            dropped_bytes_ += bytes;
            message_.append(status.ToString());
        }

        size_t dropped_bytes_;
        std::string message_;
    };

    // Record metadata for testing initial offset functionality
    // 事先写入的n个消息的长度
    static size_t initial_offset_record_sizes_[];
    // 每个消息的偏移
    static uint64_t initial_offset_last_record_offsets_[];
    // 事先写入n个消息
    static int num_initial_offset_records_;

    std::string test_file_name_;
    PosixFile* dest_;
    PosixFile* source_;
    ReportCollector report_;
    BlockWriter* writer_;
    BlockReader* reader_;
};

// 32KB = 32768B
size_t LogTest::initial_offset_record_sizes_[] = {
    10000,  // Two sizable records in first block
    10000,
    2 * kBlockSize - 1000,  // Span three blocks
    1,
    13716,                     // Consume all but two bytes of block 3.
    kBlockSize - kHeaderSize,  // Consume the entirety of block 4.
};

// 每个初始消息的偏移
uint64_t LogTest::initial_offset_last_record_offsets_[] = {
    0,
    kHeaderSize + 10000,
    2 * (kHeaderSize + 10000),
    2 * (kHeaderSize + 10000) + (2 * kBlockSize - 1000) + 3 * kHeaderSize,
    2 * (kHeaderSize + 10000) + (2 * kBlockSize - 1000) + 3 * kHeaderSize +
        kHeaderSize + 1,
    3 * kBlockSize,
};

// LogTest::initial_offset_last_record_offsets_ must be defined before this.
int LogTest::num_initial_offset_records_ =
    sizeof(LogTest::initial_offset_last_record_offsets_) / sizeof(uint64_t);
////////////////////////////////////////////////////////////////////////////////
TEST(LogTest, Empty) { ASSERT_EQ("EOF", Read()); }

TEST(LogTest, ReadWrite) {
    Write("foo");
    Write("bar");
    Write("");
    Write("xxxx");
    ASSERT_EQ("foo", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("xxxx", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ("EOF", Read());  // Make sure reads at eof work
}
TEST(LogTest, ReadWrite_BackAndForth) {  // 边写边读
    Write("foo");
    ASSERT_EQ("foo", Read());
    Write("bar");
    ASSERT_EQ("bar", Read());
    Write("");
    ASSERT_EQ("", Read());
    Write("xxxx");
    ASSERT_EQ("xxxx", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ("EOF", Read());  // Make sure reads at eof work
}
TEST(LogTest, ReadWrite_ManuallyFlush1) {  // 手动刷缓存(全部写再刷)
    ReopenForManually();

    Write("foo");
    Write("bar");
    Write("");
    Write("xxxx");

    dest_->Flush();

    ASSERT_EQ("foo", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("xxxx", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ("EOF", Read());  // Make sure reads at eof work
}
TEST(LogTest, ReadWrite_ManuallyFlush2) {  // 手动刷缓存(刷一条读一条)
    ReopenForManually();

    Write("foo");
    dest_->Flush();
    ASSERT_EQ("foo", Read());

    Write("bar");
    dest_->Flush();
    ASSERT_EQ("bar", Read());

    Write("");
    dest_->Flush();
    ASSERT_EQ("", Read());

    Write("xxxx");
    dest_->Flush();
    ASSERT_EQ("xxxx", Read());

    ASSERT_EQ("EOF", Read());
    ASSERT_EQ("EOF", Read());  // Make sure reads at eof work
}

TEST(LogTest, ManyBlocks) {
    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(NumberString(i));
    }
    for (int i = 0; i < 100000; i++) {
        ASSERT_EQ(NumberString(i), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ManyBlocks_BackAndForth) {  // 边写边读
    // // debug
    // uint64_t curr_len = 0;
    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(NumberString(i));
        // // debug
        // curr_len += (kHeaderSize + NumberString(i).size());
        // printf("i=%d curr_len: %lu\n", i, curr_len);
        ASSERT_EQ(NumberString(i), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ManyBlocks_ManuallyFlush1) {
    ReopenForManually();

    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(NumberString(i));
    }

    dest_->Flush();

    for (int i = 0; i < 100000; i++) {
        ASSERT_EQ(NumberString(i), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ManyBlocks_ManuallyFlush2) {
    ReopenForManually();

    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(NumberString(i));
        dest_->Flush();
        ASSERT_EQ(NumberString(i), Read());
    }
    ASSERT_EQ("EOF", Read());
}

// 测试碎片
TEST(LogTest, Fragmentation) {
    Write("small");
    Write(BigString("medium", 50000));
    Write(BigString("large", 100000));
    ASSERT_EQ("small", Read());
    ASSERT_EQ(BigString("medium", 50000), Read());
    ASSERT_EQ(BigString("large", 100000), Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, Fragmentation_ReadAfterWrite) {
    Write("small");
    ASSERT_EQ("small", Read());
    Write(BigString("medium", 50000));
    ASSERT_EQ(BigString("medium", 50000), Read());
    Write(BigString("large", 100000));
    ASSERT_EQ(BigString("large", 100000), Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, Fragmentation_ManuallyFlush1) {
    ReopenForManually();

    Write("small");
    Write(BigString("medium", 50000));
    Write(BigString("large", 100000));

    dest_->Flush();

    ASSERT_EQ("small", Read());
    ASSERT_EQ(BigString("medium", 50000), Read());
    ASSERT_EQ(BigString("large", 100000), Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, Fragmentation_ManuallyFlush2) {
    ReopenForManually();

    Write("small");
    dest_->Flush();
    ASSERT_EQ("small", Read());

    Write(BigString("medium", 50000));
    dest_->Flush();
    ASSERT_EQ(BigString("medium", 50000), Read());

    Write(BigString("large", 100000));
    dest_->Flush();
    ASSERT_EQ(BigString("large", 100000), Read());

    ASSERT_EQ("EOF", Read());
}

// 测试边缘
TEST(LogTest, MarginalTrailer) {  // 新测试类 文件不包含上面测试时写入的内容
    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    Write("");
    Write("bar");
    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, MarginalTrailer_ReadAfterWrite) {
    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());
    Write("");
    ASSERT_EQ("", Read());
    Write("bar");
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, MarginalTrailer_ManuallyFlush1) {
    ReopenForManually();

    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    // ASSERT_EQ(kBlockSize - kHeaderSize, WrittenBytes());
    Write("");
    Write("bar");

    dest_->Flush();

    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, MarginalTrailer_ManuallyFlush2) {
    ReopenForManually();

    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    dest_->Flush();
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());

    Write("");
    dest_->Flush();
    ASSERT_EQ("", Read());

    Write("bar");
    dest_->Flush();
    ASSERT_EQ("bar", Read());

    ASSERT_EQ("EOF", Read());
}

// 测试边缘2
TEST(LogTest, MarginalTrailer2) {
    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    Write("bar");
    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("", ReportMessage());
}
TEST(LogTest, MarginalTrailer2_ReadAfterWrite) {
    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());
    Write("bar");
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("", ReportMessage());
}
TEST(LogTest, MarginalTrailer2_ManuallyFlush1) {
    ReopenForManually();

    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    // ASSERT_EQ(kBlockSize - kHeaderSize, WrittenBytes());
    Write("bar");

    dest_->Flush();

    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("", ReportMessage());
}
TEST(LogTest, MarginalTrailer2_ManuallyFlush2) {
    ReopenForManually();

    // Make a trailer that is exactly the same length as an empty record.
    const int n = kBlockSize - 2 * kHeaderSize;
    Write(BigString("foo", n));
    dest_->Flush();
    ASSERT_EQ(kBlockSize - kHeaderSize, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());

    Write("bar");
    dest_->Flush();
    ASSERT_EQ("bar", Read());

    ASSERT_EQ("EOF", Read());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("", ReportMessage());
}

// 测试短尾
TEST(LogTest, ShortTrailer) {
    const int n = kBlockSize - 2 * kHeaderSize + 4;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize + 4, static_cast<int>(WrittenBytes()));
    Write("");
    Write("bar");
    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ShortTrailer_ReadAfterWrite) {
    const int n = kBlockSize - 2 * kHeaderSize + 4;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize + 4, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());
    Write("");
    Write("bar");
    ASSERT_EQ("", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ShortTrailer_ManuallyFlush1) {
    ReopenForManually();

    const int n = kBlockSize - 2 * kHeaderSize + 4;
    Write(BigString("foo", n));
    // ASSERT_EQ(kBlockSize - kHeaderSize + 4, WrittenBytes());
    Write("");
    Write("bar");

    dest_->Flush();

    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("", Read());
    ASSERT_EQ("bar", Read());
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, ShortTrailer_ManuallyFlush2) {
    ReopenForManually();

    const int n = kBlockSize - 2 * kHeaderSize + 4;
    Write(BigString("foo", n));
    dest_->Flush();
    ASSERT_EQ(kBlockSize - kHeaderSize + 4, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());

    Write("");
    dest_->Flush();
    ASSERT_EQ("", Read());

    Write("bar");
    dest_->Flush();
    ASSERT_EQ("bar", Read());

    ASSERT_EQ("EOF", Read());
}

// 对齐
TEST(LogTest, AlignedEof) {
    const int n = kBlockSize - 2 * kHeaderSize + 4;
    Write(BigString("foo", n));
    ASSERT_EQ(kBlockSize - kHeaderSize + 4, static_cast<int>(WrittenBytes()));
    ASSERT_EQ(BigString("foo", n), Read());
    ASSERT_EQ("EOF", Read());
}

// 测试追加写
TEST(LogTest, OpenForAppend) {
    Write("xxx");
    ReopenForAppend();
    Write("world");
    ASSERT_EQ("xxx", Read());
    ASSERT_EQ("world", Read());
    ASSERT_EQ("EOF", Read());
}

TEST(LogTest, RandomRead) {
    const int N = 500;
    test::Random write_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(RandomSkewedString(i, &write_rnd));
    }
    test::Random read_rnd(301);
    for (int i = 0; i < N; i++) {
        ASSERT_EQ(RandomSkewedString(i, &read_rnd), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, RandomRead_ReadAfterWrite) {
    const int N = 500;
    test::Random write_rnd(301);
    test::Random read_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(RandomSkewedString(i, &write_rnd));
        ASSERT_EQ(RandomSkewedString(i, &read_rnd), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, RandomRead_ManuallyFlush1) {
    ReopenForManually();

    const int N = 500;
    test::Random write_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(RandomSkewedString(i, &write_rnd));
    }

    dest_->Flush();

    test::Random read_rnd(301);
    for (int i = 0; i < N; i++) {
        ASSERT_EQ(RandomSkewedString(i, &read_rnd), Read());
    }
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, RandomRead_ManuallyFlush2) {
    ReopenForManually();

    const int N = 500;
    test::Random write_rnd(301);
    test::Random read_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(RandomSkewedString(i, &write_rnd));
        dest_->Flush();
        ASSERT_EQ(RandomSkewedString(i, &read_rnd), Read());
    }

    ASSERT_EQ("EOF", Read());
}

TEST(LogTest, SkipIntoMultiRecord) {
    // Consider a fragmented record:
    //    first(R1), middle(R1), last(R1), first(R2)
    // If initial_offset points to a record after first(R1) but before first(R2)
    // incomplete fragment errors are not actual errors, and must be suppressed
    // until a new first or full record is encountered.
    Write(BigString("foo", 3 * kBlockSize));
    Write("correct");
    StartReadingAt(kBlockSize);

    ASSERT_EQ("correct", Read());
    ASSERT_EQ("", ReportMessage());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, SkipIntoMultiRecord_ReadAfterWrite) {
    Write(BigString("foo", 3 * kBlockSize));
    Write("correct");
    StartReadingAt(kBlockSize);
    ASSERT_EQ("correct", Read());
    Write(BigString("bar", 3 * kBlockSize));
    ASSERT_EQ(BigString("bar", 3 * kBlockSize), Read());
    Write("yet_correct");
    ASSERT_EQ("yet_correct", Read());

    ASSERT_EQ("", ReportMessage());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, SkipIntoMultiRecord_ReadAfterWrite_minus) {
    Write(BigString("foo", 3 * kBlockSize));
    Write("correct");
    StartReadingAt(kBlockSize - 1);
    ASSERT_EQ("correct", Read());
    Write(BigString("bar", 3 * kBlockSize));
    ASSERT_EQ(BigString("bar", 3 * kBlockSize), Read());
    Write("yet_correct");
    ASSERT_EQ("yet_correct", Read());

    ASSERT_EQ("", ReportMessage());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, SkipIntoMultiRecord_ReadAfterWrite_plus) {
    Write(BigString("foo", 3 * kBlockSize));
    Write("correct");
    StartReadingAt(kBlockSize + 1);
    ASSERT_EQ("correct", Read());
    Write(BigString("bar", 3 * kBlockSize));
    ASSERT_EQ(BigString("bar", 3 * kBlockSize), Read());
    Write("yet_correct");
    ASSERT_EQ("yet_correct", Read());

    ASSERT_EQ("EOF", Read());
}
TEST(LogTest, SkipIntoMultiRecord_ManullyFlush1) {
    ReopenForManually();

    Write(BigString("foo", 3 * kBlockSize));
    Write("correct");
    dest_->Flush();
    StartReadingAt(kBlockSize);

    ASSERT_EQ("correct", Read());
    ASSERT_EQ("", ReportMessage());
    ASSERT_EQ(0, static_cast<int>(DroppedBytes()));
    ASSERT_EQ("EOF", Read());
}

TEST(LogTest, ReadStart) { CheckInitialOffsetRecord(0, 0); }
TEST(LogTest, ReadStart_ReadAfterWrite) {
    CheckInitialOffsetRecord_ReadAfterWrite();
}
TEST(LogTest, ReadSecondOneOff) { CheckInitialOffsetRecord(1, 1); }
TEST(LogTest, ReadSecondTenThousand) { CheckInitialOffsetRecord(10000, 1); }
TEST(LogTest, ReadSecondStart) { CheckInitialOffsetRecord(10007, 1); }
TEST(LogTest, ReadThirdOneOff) { CheckInitialOffsetRecord(10008, 2); }
TEST(LogTest, ReadThirdStart) { CheckInitialOffsetRecord(20014, 2); }
TEST(LogTest, ReadFourthOneOff) { CheckInitialOffsetRecord(20015, 3); }

TEST(LogTest, ReadFourthFirstBlockTrailer) {
    CheckInitialOffsetRecord(kBlockSize - 4, 3);
}

TEST(LogTest, ReadFourthMiddleBlock) {
    CheckInitialOffsetRecord(kBlockSize + 1, 3);
}

TEST(LogTest, ReadFourthLastBlock) {
    CheckInitialOffsetRecord(2 * kBlockSize + 1, 3);
}

TEST(LogTest, ReadFourthStart) {
    CheckInitialOffsetRecord(
        2 * (kHeaderSize + 1000) + (2 * kBlockSize - 1000) + 3 * kHeaderSize,
        3);

    CheckInitialOffsetRecord(
        2 * (kHeaderSize + 10000) + (2 * kBlockSize - 1000) + 3 * kHeaderSize,
        3);
}

TEST(LogTest, ReadInitialOffsetIntoBlockPadding) {
    CheckInitialOffsetRecord(3 * kBlockSize - 3, 5);
}

TEST(LogTest, ReadEnd) { CheckOffsetPastEndReturnsNoRecords(0); }
TEST(LogTest, ReadPastEnd) { CheckOffsetPastEndReturnsNoRecords(5); }

// 检查写入的offset
TEST(LogTest, WriteOffset) { CheckWriteOffset(); }

// 检查带有尾部写入的offset
TEST(LogTest, WriteOffsetWithTail1) { CheckWriteOffsetWithTail(false); }
TEST(LogTest, WriteOffsetWithTail2) { CheckWriteOffsetWithTail(true); }
TEST(LogTest, CheckWriteOffsetWithTail_ReadAfterWrite1) {
    CheckWriteOffsetWithTail_ReadAfterWrite(false);
}
TEST(LogTest, CheckWriteOffsetWithTail_ReadAfterWrite2) {
    CheckWriteOffsetWithTail_ReadAfterWrite(true);
}

// 检查Append写入的offset
TEST(LogTest, AppendWriteOffset1) { CheckAppendWriteOffset1(); }
TEST(LogTest, AppendWriteOffset2) { CheckAppendWriteOffset2(); }
TEST(LogTest, AppendWriteOffset3) { CheckAppendWriteOffset3(); }
TEST(LogTest, AppendWriteOffset4) { CheckAppendWriteOffset4(); }

// 检查手动flush的写入offset
TEST(LogTest, ManuallyWriteOffset) { CheckManuallyWriteOffset(); }
TEST(LogTest, ManuallyWriteOffset1) { CheckManuallyWriteOffset1(); }
TEST(LogTest, ManuallyWriteOffset2) { CheckManuallyWriteOffset2(); }
TEST(LogTest, ManuallyWriteOffset3) { CheckManuallyWriteOffset3(); }
TEST(LogTest, ManuallyWriteOffset4) { CheckManuallyWriteOffset4(); }

// 检查end_offset
TEST(LogTest, EndOffset) { CheckEndOffset(); }

// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 < kHeadSize
TEST(LogTest, UncompleteOffset_0) {
    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append("123"));
        ASSERT_OK(dest_->Flush());
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)), 3);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write("xxx");

    // 从指定的偏移读消息
    StartReadingAt(3);
    ASSERT_EQ("xxx", Read());
}
// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 == kHeadSize
TEST(LogTest, UncompleteOffset_1) {
    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append("1234567"));
        ASSERT_OK(dest_->Flush());
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)), 7);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write("xxx");

    // 从指定的偏移读消息
    StartReadingAt(7);
    ASSERT_EQ("xxx", Read());
}
// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 > kHeadSize
TEST(LogTest, UncompleteOffset_2) {
    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append("12345678"));
        ASSERT_OK(dest_->Flush());
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)), 8);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write("xxx");

    // 从指定的偏移读消息
    StartReadingAt(8);
    ASSERT_EQ("xxx", Read());
}
// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 > kBlockSize
TEST(LogTest, UncompleteOffset_3) {
    const int kInitialLen = 32 * 1024 + 1;
    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append(BigString("123", kInitialLen)));
        ASSERT_OK(dest_->Flush());
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)),
                  kInitialLen);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write("xxx");

    // 从指定的偏移读消息
    StartReadingAt(kInitialLen);
    ASSERT_EQ("xxx", Read());
}

// offset不是完整的记录, 且 读偏移 < 写偏移.
TEST(LogTest, UncompleteOffset_RD_LE_WR) {
    test::Random write_rnd(test::RandomSeed());
    for (int idx = 0; idx < 13; ++idx) {
        Write(RandomSkewedString(idx, &write_rnd));
    }
    uint64_t read_offset = writer_->LastRecordEndOffset();

    std::vector<std::string> vec;
    for (int idx = 0; idx < 5; ++idx) {
        std::string tmp_str = RandomSkewedString(idx, &write_rnd);
        vec.push_back(tmp_str);
        Write(tmp_str);
    }

    const int kUncompleteLen = 173;
    const int kInitialLen    = writer_->LastRecordEndOffset() + kUncompleteLen;
    {
        ASSERT_OK(dest_->Append(BigString("123", kUncompleteLen)));
        ASSERT_OK(dest_->Flush());
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            dest_ = NULL;
        }
        if (NULL != writer_) {
            delete writer_;
            writer_ = NULL;
        }
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)),
                  kInitialLen);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write("xxx");

    // 从指定的偏移读消息
    StartReadingAt(read_offset);
    for (std::vector<std::string>::iterator iter = vec.begin();
         iter != vec.end(); ++iter) {
        ASSERT_EQ(*iter, Read());
    }
    ASSERT_EQ("xxx", Read());
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
