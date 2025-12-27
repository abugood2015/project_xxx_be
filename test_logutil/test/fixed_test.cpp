// Author: Larry Meng

#include <logutil/coding.h>
#include <logutil/fixed_writer.h>
#include <logutil/fixed_reader.h>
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

class LogTest {
 public:
    LogTest() {
        // 目标文件
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        test_file_name_ = test_dir + "/fixed_file.dat";
        // 先删除文件
        PosixFile::DeleteFile(test_file_name_);
        ASSERT_TRUE(!PosixFile::FileExists(test_file_name_));
        {
            int fd;
            ASSERT_OK(PosixFile::TruncOpen(test_file_name_, &fd));
            dest_   = new PosixFile(test_file_name_, fd);
            writer_ = new FixedWriter<uint64_t, sizeof(uint64_t)>(dest_);
        }
        {
            int fd;
            ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
            source_ = new PosixFile(test_file_name_, fd);
            reader_ = new FixedReader<uint64_t, sizeof(uint64_t)>(
                source_, 0 /*initial_offset*/);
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
        dest_   = new PosixFile(test_file_name_, fd);
        writer_ = new FixedWriter<uint64_t, sizeof(uint64_t)>(
            dest_, PosixFile::GetFileSize(test_file_name_));
    }
    // 重新以手动Flush的方式打开
    void ReopenForManually() {
        dest_->Close();
        delete dest_;
        delete writer_;

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(test_file_name_, &fd));
        dest_   = new PosixFile(test_file_name_, fd);
        writer_ = new FixedWriter<uint64_t, sizeof(uint64_t)>(
            dest_, false /* auto_flush*/);
    }

    // 写入一条消息
    void Write(uint64_t value) {
        char buf[8];
        EncodeFixed64(buf, value);
        writer_->AddRecord(Slice(buf, 8));
    }

    size_t WrittenBytes() const {
        return PosixFile::GetFileSize(test_file_name_);
    }

    // 读出一条消息
    uint64_t Read(bool* p_eof) {
        std::string scratch;
        Slice record;
        if (reader_->ReadRecord(&record, &scratch)) {
            *p_eof = false;
            return DecodeFixed64(record.data());
        } else {
            *p_eof = true;
            return 0;
        }
    }

    // 从指定的偏移读消息
    void StartReadingAt(uint64_t initial_offset) {
        source_->Close();
        delete source_;
        delete reader_;
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name_, &fd));
        source_ = new PosixFile(test_file_name_, fd);
        reader_ = new FixedReader<uint64_t, sizeof(uint64_t)>(source_,
                                                              initial_offset);
    }

    // 读偏移超过文件末尾
    void CheckOffsetPastEndReturnsNoRecords(uint64_t offset_past_end) {
        Write(12345678);
        Write(23456789);
        Write(0);
        Write(101);
        Write(99110);

        StartReadingAt(WrittenBytes() + offset_past_end);

        Slice record;
        std::string scratch;
        // 返回false就对了
        ASSERT_TRUE(!reader_->ReadRecord(&record, &scratch));
    }

    void CheckAppendOffset() {
        const int kInitialNum = 371;
        test::Random write_rnd(1301);
        for (int idx = 0; idx < kInitialNum; ++idx) {
            Write(write_rnd.Next());
        }
        ReopenForAppend();
        StartReadingAt(WrittenBytes());

        test::Random write2_rnd(301);
        test::Random read_rnd(301);
        bool eof;
        for (int idx = 0; idx < 100000; ++idx) {
            Write(write2_rnd.Next());
            ASSERT_EQ((idx + kInitialNum) * sizeof(uint64_t),
                      writer_->LastRecordOffset());

            // 判断读取到的消息是否正确
            ASSERT_EQ(read_rnd.Next(), Read(&eof));
            // 判断消息在文件的偏移是否正确
            ASSERT_EQ((idx + kInitialNum) * sizeof(uint64_t),
                      reader_->LastRecordOffset());
        }
    }

    void CheckManuallyOffset() {
        uint64_t records_arr[] = {123456, 23445, 0,      1,
                                  9,      11111, 999999, 987654};
        const int kArrLen      = sizeof(records_arr) / sizeof(*records_arr);

        ReopenForManually();
        bool eof;
        for (int i = 0; i < kArrLen; i++) {
            Write(records_arr[i]);
            // 一条一条地: 手动刷缓存
            dest_->Flush();
            ASSERT_EQ(i * sizeof(uint64_t), writer_->LastRecordOffset());
            // 读取
            {
                // 判断读取到的消息是否正确
                ASSERT_EQ(records_arr[i], Read(&eof));
                // 判断消息在文件的偏移是否正确
                ASSERT_EQ(i * sizeof(uint64_t), reader_->LastRecordOffset());
            }
        }

        // 先删除文件
        PosixFile::DeleteFile(test_file_name_);
        ASSERT_TRUE(!PosixFile::FileExists(test_file_name_));
        // 重新打开
        ReopenForManually();
        // 写入
        for (int i = 0; i < kArrLen; i++) {
            Write(records_arr[i]);
        }
        // 最后: 手动刷缓存
        dest_->Flush();
        // 读文件
        StartReadingAt(0);
        for (int i = 0; i < kArrLen; i++) {
            // 判断读取到的消息是否正确
            ASSERT_EQ(records_arr[i], Read(&eof));
            // 判断消息在文件的偏移是否正确
            ASSERT_EQ(i * sizeof(uint64_t), reader_->LastRecordOffset());
        }
    }

    void CheckEndOffset() {
        bool eof;
        for (int idx = 1; idx <= 2313; ++idx) {
            Write(idx);
            ASSERT_EQ(idx * sizeof(uint64_t), writer_->LastRecordEndOffset());
            ASSERT_EQ(idx, static_cast<int>(Read(&eof)));
            ASSERT_EQ(idx * sizeof(uint64_t), reader_->LastRecordEndOffset());
        }
    }
    void CheckEndOffset2() {
        ReopenForManually();
        bool eof;
        for (int idx = 1; idx <= 2313; ++idx) {
            Write(idx);
            ASSERT_EQ(idx * sizeof(uint64_t), writer_->LastRecordEndOffset());
        }
        // 最后: 手动刷缓存
        dest_->Flush();
        for (int idx = 1; idx <= 2313; ++idx) {
            ASSERT_EQ(idx, static_cast<int>(Read(&eof)));
            ASSERT_EQ(idx * sizeof(uint64_t), reader_->LastRecordEndOffset());
        }
    }

 protected:
    std::string test_file_name_;
    PosixFile* dest_;
    PosixFile* source_;
    FixedWriter<uint64_t, sizeof(uint64_t)>* writer_;
    FixedReader<uint64_t, sizeof(uint64_t)>* reader_;
};
////////////////////////////////////////////////////////////////////////////////
TEST(LogTest, Empty) {
    bool eof = false;
    Read(&eof);
    ASSERT_TRUE(eof);
}

TEST(LogTest, ReadWrite) {
    bool eof = true;

    Write(123);
    Write(456);
    Write(0);
    Write(99999);

    ASSERT_EQ(123, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(456, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(0, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(99999, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Read(&eof);
    ASSERT_TRUE(eof);
    Read(&eof);  // Make sure reads at eof work
    ASSERT_TRUE(eof);
}
TEST(LogTest, ReadWrite_BackAndForth) {  // 边写边读
    bool eof = true;

    Write(123);
    ASSERT_EQ(123, static_cast<int>(Read(&eof)));
    Write(456);
    ASSERT_EQ(456, static_cast<int>(Read(&eof)));
    Write(0);
    ASSERT_EQ(0, static_cast<int>(Read(&eof)));
    Write(99999);
    ASSERT_EQ(99999, static_cast<int>(Read(&eof)));

    Read(&eof);
    ASSERT_TRUE(eof);
    Read(&eof);  // Make sure reads at eof work
    ASSERT_TRUE(eof);
}
TEST(LogTest, ReadWrite_ManuallyFlush1) {  // 手动刷缓存(全部写再刷)
    ReopenForManually();

    Write(123);
    Write(456);
    Write(0);
    Write(99999);

    dest_->Flush();

    bool eof = true;
    ASSERT_EQ(123, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(456, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(0, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(99999, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Read(&eof);
    ASSERT_TRUE(eof);
    Read(&eof);  // Make sure reads at eof work
    ASSERT_TRUE(eof);
}
TEST(LogTest, ReadWrite_ManuallyFlush2) {  // 手动刷缓存(刷一条读一条)
    ReopenForManually();
    bool eof = true;

    Write(123);
    dest_->Flush();
    ASSERT_EQ(123, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Write(456);
    dest_->Flush();
    ASSERT_EQ(456, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Write(0);
    dest_->Flush();
    ASSERT_EQ(0, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Write(99999);
    dest_->Flush();
    ASSERT_EQ(99999, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);

    Read(&eof);
    ASSERT_TRUE(eof);
    Read(&eof);  // Make sure reads at eof work
    ASSERT_TRUE(eof);
}

TEST(LogTest, ManyBlocks) {
    for (int i = 0; i < 1000000; i++) {  // 写入100W条消息
        Write(i);
    }
    bool eof = true;
    for (int i = 0; i < 1000000; i++) {
        ASSERT_EQ(i, static_cast<int>(Read(&eof)));
    }

    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, ManyBlocks_BackAndForth) {  // 边写边读
    bool eof = true;
    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(i);
        ASSERT_EQ(i, static_cast<int>(Read(&eof)));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, ManyBlocks_ManuallyFlush1) {
    ReopenForManually();

    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(i);
    }

    dest_->Flush();

    bool eof = true;
    for (int i = 0; i < 100000; i++) {
        ASSERT_EQ(i, static_cast<int>(Read(&eof)));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, ManyBlocks_ManuallyFlush2) {
    ReopenForManually();

    bool eof = true;
    for (int i = 0; i < 100000; i++) {  // 写入10W条消息
        Write(i);
        dest_->Flush();
        ASSERT_EQ(i, static_cast<int>(Read(&eof)));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}

// 测试追加写
TEST(LogTest, OpenForAppend) {
    Write(123);
    ReopenForAppend();
    Write(456);

    bool eof = true;
    ASSERT_EQ(123, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    ASSERT_EQ(456, static_cast<int>(Read(&eof)));
    ASSERT_TRUE(!eof);
    Read(&eof);
    ASSERT_TRUE(eof);
}

TEST(LogTest, RandomRead) {
    const int N = 500;
    test::Random write_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(write_rnd.Next());
    }
    test::Random read_rnd(301);
    bool eof = true;
    for (int i = 0; i < N; i++) {
        ASSERT_EQ(read_rnd.Next(), Read(&eof));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, RandomRead_ReadAfterWrite) {
    const int N = 500;
    test::Random write_rnd(301);
    test::Random read_rnd(301);
    bool eof = true;
    for (int i = 0; i < N; i++) {
        Write(write_rnd.Next());
        ASSERT_EQ(read_rnd.Next(), Read(&eof));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, RandomRead_ManuallyFlush1) {
    ReopenForManually();

    const int N = 500;
    test::Random write_rnd(301);
    for (int i = 0; i < N; i++) {
        Write(write_rnd.Next());
    }

    dest_->Flush();

    test::Random read_rnd(301);
    bool eof = true;
    for (int i = 0; i < N; i++) {
        ASSERT_EQ(read_rnd.Next(), Read(&eof));
    }
    Read(&eof);
    ASSERT_TRUE(eof);
}
TEST(LogTest, RandomRead_ManuallyFlush2) {
    ReopenForManually();

    const int N = 500;
    test::Random write_rnd(301);
    test::Random read_rnd(301);
    bool eof = true;
    for (int i = 0; i < N; i++) {
        Write(write_rnd.Next());
        dest_->Flush();
        ASSERT_EQ(read_rnd.Next(), Read(&eof));
    }

    Read(&eof);
    ASSERT_TRUE(eof);
}

TEST(LogTest, CheckOffset) {
    test::Random write_rnd(1101);
    test::Random read_rnd(1101);
    bool eof = true;
    for (int idx = 0; idx < 100000; ++idx) {
        Write(write_rnd.Next());
        ASSERT_EQ(idx * sizeof(uint64_t), writer_->LastRecordOffset());

        // 判断读取到的消息是否正确
        ASSERT_EQ(read_rnd.Next(), Read(&eof));
        // 判断消息在文件的偏移是否正确
        ASSERT_EQ(idx * sizeof(uint64_t), reader_->LastRecordOffset());
    }
}

TEST(LogTest, ReadEnd) { CheckOffsetPastEndReturnsNoRecords(0); }
TEST(LogTest, ReadPastEnd) { CheckOffsetPastEndReturnsNoRecords(5); }

// 检查Append写入的offset
TEST(LogTest, AppendOffset) { CheckAppendOffset(); }

// 检查手动flush的写入offset
TEST(LogTest, ManuallyOffset) { CheckManuallyOffset(); }

// 检查end_offset
TEST(LogTest, EndOffset) { CheckEndOffset(); }
TEST(LogTest, EndOffset2) { CheckEndOffset2(); }

// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 < ITEM_SIZE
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
    Write(12345678);

    // 从指定的偏移读消息
    StartReadingAt(3);
    bool eof;
    ASSERT_EQ(12345678, static_cast<int>(Read(&eof)));
}

// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移 > ITEM_SIZE
TEST(LogTest, UncompleteOffset_1) {
    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append("123456789"));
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
        ASSERT_EQ(static_cast<int>(PosixFile::GetFileSize(test_file_name_)), 9);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write(12345678);

    // 从指定的偏移读消息
    StartReadingAt(9);
    bool eof;
    ASSERT_EQ(12345678, static_cast<int>(Read(&eof)));
}

// offset不是完整的记录, 且 读偏移 == 写偏移.
// 偏移前有完整的记录
TEST(LogTest, UncompleteOffset_2) {
    Write(1234);
    Write(5678);
    Write(11111);

    // 写入几个字节的数据在开头
    {
        ASSERT_OK(dest_->Append("12345"));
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
                  3 * 8 + 5);
    }

    // 重新打开然后追加写
    ReopenForAppend();
    Write(12345678);

    // 从指定的偏移读消息
    StartReadingAt(3 * 8 + 5);
    bool eof;
    ASSERT_EQ(12345678, static_cast<int>(Read(&eof)));
}

// offset不是完整的记录, 且 读偏移 < 写偏移.
TEST(LogTest, UncompleteOffset_RD_LE_WR) {
    test::Random write_rnd(test::RandomSeed());
    for (int idx = 0; idx < 300; ++idx) {
        Write(write_rnd.Next());
    }
    uint64_t read_offset = writer_->LastRecordEndOffset();

    std::vector<uint64_t> vec;
    for (int idx = 0; idx < 131; ++idx) {
        uint32_t tmp_val = write_rnd.Next();
        vec.push_back(tmp_val);
        Write(tmp_val);
    }

    const int kUncompleteLen = 7;  // 小于8, 方便下面的测试.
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
    Write(12345678);

    // 从指定的偏移读消息
    StartReadingAt(read_offset);
    bool eof;
    for (std::vector<uint64_t>::iterator iter = vec.begin(); iter != vec.end();
         ++iter) {
        ASSERT_EQ(*iter, Read(&eof));
    }
    ASSERT_EQ(12345678, static_cast<int>(Read(&eof)));
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
