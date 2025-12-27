// Author: Larry Meng

// 迫使off_t(`lseek`参数)为64位
#define _FILE_OFFSET_BITS 64
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>

#include <logutil/singleton.h>
#include <logutil/failed_manager.h>
#include <logutil/util.h>

#include <json/json.h>
#include <fstream>

#include <boost/smart_ptr.hpp>
#include <boost/filesystem.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

#define FILE_PREFIX "failed"

// 构建由`partial_string`组成且长度为n的字符串.
static std::string BigString(const std::string& partial_string, size_t n) {
    std::string result;
    while (result.size() < n) {
        result.append(partial_string);
    }
    result.resize(n);
    return result;
}

class FailedManagerTest {
 public:
    FailedManagerTest() : failed_dir_(""), rnd_(test::RandomSeed()) {
        // 目标目录
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        failed_dir_ = test_dir + "/failed";
        // 先删除目录
        boost::filesystem::remove_all(failed_dir_);
        ASSERT_TRUE(!PosixFile::DirExists(failed_dir_));
    }

    ~FailedManagerTest() {}

    // 生成数据项
    xxx::logutil::WalOutput GenItemImpl(uint64_t* p_ptr) {
        xxx::logutil::WalOutput item;

        {
            // Up to 2^6 - 1, but typically much smaller
            int len = 3 + rnd_.Skewed(8);
            std::string topic;
            test::RandomString(&rnd_, len, &topic);
            item.set_topic(topic);
        }

        {
            // Up to 2^18 - 1, but typically much smaller
            int len = 13 + rnd_.Skewed(18);
            std::string payload;
            test::RandomString(&rnd_, len, &payload);
            item.set_payload(payload);
        }

        if (NULL == p_ptr) {
            uint32_t fileno = 1 + rnd_.Skewed(8);
            uint32_t offset = 23 + rnd_.Skewed(32);
            uint64_t ptr    = ToPtr(fileno, offset);
            item.set_ptr(ptr);
        } else {
            item.set_ptr(*p_ptr);
        }

        return item;
    }
    xxx::logutil::WalOutput GenItem() { return GenItemImpl(NULL); }
    xxx::logutil::WalOutput GenItem(uint64_t ptr) {
        return GenItemImpl(&ptr);
    }
    // 生成大的数据项
    xxx::logutil::WalOutput GenBigItem(int len) {
        xxx::logutil::WalOutput item;

        {
            // Up to 2^6 - 1, but typically much smaller
            int len = 3 + rnd_.Skewed(8);
            std::string topic;
            test::RandomString(&rnd_, len, &topic);
            item.set_topic(topic);
        }

        item.set_payload(BigString("bigstring", len));

        {
            uint32_t fileno = 1 + rnd_.Skewed(8);
            uint32_t offset = 23 + rnd_.Skewed(32);
            uint64_t ptr    = ToPtr(fileno, offset);
            item.set_ptr(ptr);
        }

        return item;
    }

    // 判断item是否一样
    static bool JudgeItem(const xxx::logutil::WalOutput& item1,
                          const xxx::logutil::WalOutput& item2) {
        if (item1.topic() == item2.topic() &&
            item1.payload() == item2.payload() && item1.ptr() == item2.ptr()) {
            return true;
        }
        // // debug
        // printf("item1.topic: %s\n", item1.topic().c_str());
        // printf("item2.topic: %s\n", item2.topic().c_str());
        // printf("------------------------\n");
        // printf("item1.payload: %s\n", item1.payload().c_str());
        // printf("item2.payload: %s\n", item2.payload().c_str());
        // printf("------------------------\n");
        // printf("item1.ptr: %lu\n", item1.ptr());
        // printf("item2.ptr: %lu\n", item2.ptr());
        // //////////////////////////////////// end_of_debug
        return false;
    }
    void PrintItem(const xxx::logutil::WalOutput& item) {
        printf("topic: %s\n", item.topic().c_str());
        printf("payload: %s\n", item.payload().c_str());
        printf("ptr: %lu\n\n", item.ptr());
    }

    // 提前将指定数量的item写入指定的文件
    uint32_t InitWritten(uint32_t fileno, xxx::logutil::WalOutput arr[],
                         int num, uint32_t offset_arr[]) {
        // 先创建目录
        PosixFile::CreateDir(failed_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        BlockWriter writer(&dest);

        for (int idx = 0; idx < num; ++idx) {
            arr[idx] = GenItem();
            {
                std::string msg;
                arr[idx].SerializeToString(&msg);
                ASSERT_OK(writer.AddRecord(Slice(msg)));
            }
            offset_arr[idx] = writer.LastRecordEndOffset();
        }

        dest.Close();
        return offset_arr[num - 1];
    }
    // 提前将指定数量的item(指定ptr)写入指定的文件
    uint32_t InitWritten_SpecifyPtr(uint32_t fileno,
                                    xxx::logutil::WalOutput arr[], int num,
                                    uint32_t offset_arr[], uint64_t ptr_arr[]) {
        // 先创建目录
        PosixFile::CreateDir(failed_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        BlockWriter writer(&dest);

        for (int idx = 0; idx < num; ++idx) {
            arr[idx] = GenItem(ptr_arr[idx]);
            {
                std::string msg;
                arr[idx].SerializeToString(&msg);
                ASSERT_OK(writer.AddRecord(Slice(msg)));
            }
            offset_arr[idx] = writer.LastRecordEndOffset();
        }

        dest.Close();
        return offset_arr[num - 1];
    }
    // 提前创建指定大小的文件
    void InitWritten_FileSize(uint32_t fileno, off_t file_size) {
        // 先创建目录
        PosixFile::CreateDir(failed_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        assert((file_size - 1) == lseek(fd, file_size - 1, SEEK_SET));
        {
            char buf[1];
            buf[0] = 'A';
            write(fd, buf, 1);
        }
        ::close(fd);

        struct ::stat file_stat;
        assert(0 == ::stat(filename.c_str(), &file_stat));
        assert(static_cast<uint64_t>(file_stat.st_size) ==
               static_cast<uint64_t>(file_size));
    }

    std::string MakeFileName(uint32_t fileno) {
        char sz_filename[100];
        snprintf(sz_filename, sizeof(sz_filename), "%s/%s.%u",
                 failed_dir_.c_str(), FILE_PREFIX, fileno);
        return sz_filename;
    }

    // 写入json文件
    void SaveJson(uint32_t fileno, uint32_t offset) {
        Json::Value root;
        root["fileno"] = Json::Value(fileno);
        root["offset"] = Json::Value(offset);

        // 文件名
        char sz_filename[100];
        snprintf(sz_filename, sizeof(sz_filename), "%s/%s", failed_dir_.c_str(),
                 "tail.json");

        std::ofstream os;
        os.open(sz_filename);
        assert(os.is_open());
        Json::StreamWriterBuilder builder;
        boost::scoped_ptr<Json::StreamWriter> writer(builder.newStreamWriter());
        writer->write(root, &os);
        os.close();
    }

 protected:
    std::string failed_dir_;
    test::Random rnd_;
};

/**
 * 日志回调
 *
 * `level`: 日志级别
 * `buf`: 日志内容
 */
void LogCB(int level, const char* buf) {
    char sz_level[16];
    switch (level) {
        case LOG_LEVEL_TRACE:
            snprintf(sz_level, sizeof(sz_level), "TRACE");
            break;
        case LOG_LEVEL_DEBUG:
            snprintf(sz_level, sizeof(sz_level), "DEBUG");
            break;
        case LOG_LEVEL_INFO:
            snprintf(sz_level, sizeof(sz_level), "INFO");
            break;
        case LOG_LEVEL_WARN:
            snprintf(sz_level, sizeof(sz_level), "WARN");
            break;
        case LOG_LEVEL_ERROR:
            snprintf(sz_level, sizeof(sz_level), "ERROR");
            break;
        case LOG_LEVEL_FATAL:
            snprintf(sz_level, sizeof(sz_level), "FATAL");
            break;
    }

    fprintf(stderr, "%s\t%s\n", sz_level, buf);
}

// 列表为空
TEST(FailedManagerTest, Empty) {
    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, 0 /*replay_ptr*/,
                                              NULL);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        // PrintItem(wr_item);
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalOutput wr_item1 = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item1));
        // 写
        xxx::logutil::WalOutput wr_item2 = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item2));
        // 读
        xxx::logutil::WalOutput rd_item1;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item1));
        ASSERT_TRUE(JudgeItem(wr_item1, rd_item1));
        // 读
        xxx::logutil::WalOutput rd_item2;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item2));
        ASSERT_TRUE(JudgeItem(wr_item2, rd_item2));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 过滤: 重放ptr为0
TEST(FailedManagerTest, Filter_ptr0) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    InitWritten(init_fileno, item_arr, kInitNum, offset_arr);

    // 保存json文件
    SaveJson(0 /* read_fileno */, 0 /* read_offset */);

    // 初始化:
    // replay_ptr为0意味着当前的失败数据全部要过滤(因为WAL要重放这些内容)
    Singleton<FailedManager>::instance().Init(failed_dir_, 0 /*replay_ptr*/,
                                              LogCB);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 过滤: 重放ptr在中间
TEST(FailedManagerTest, Filter_ptr1) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 9910;

    // 保存json文件
    SaveJson(0 /* read_fileno */, 0 /* read_offset */);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    // 读: wal_ptr == 13
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[1]));
    }
    // 读: wal_ptr == 9910
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[2]));
    }
    // 读: wal_ptr == 8000
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[4]));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 过滤: 重放ptr在start_written_ptr后面
TEST(FailedManagerTest, Filter_ptr2) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 13000;

    // 保存json文件
    SaveJson(0 /* read_fileno */, 0 /* read_offset */);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    for (int idx = 0; idx < kInitNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[idx]));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 列表只有一个文件, 并且: read_fileno < written_fileno
TEST(FailedManagerTest, OnlyOne_RD_LE_WR) {
    // 先提前写入一些数据
    uint32_t init_fileno = 1;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 13001;

    // 保存json文件
    SaveJson(0 /* read_fileno */, offset_arr[2]);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    for (int idx = 0; idx < kInitNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[idx]));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    for (int idx = 0; idx < 10000; ++idx) {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 列表只有一个文件, 并且: read_fileno == written_fileno
// 其中, read_offset为0
TEST(FailedManagerTest, OnlyOne_RD_EQ_WR_offset0) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 13001;

    // 保存json文件
    SaveJson(init_fileno /* read_fileno */, 0 /* read_offset */);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    for (int idx = 0; idx < kInitNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[idx]));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    for (int idx = 0; idx < 10; ++idx) {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 列表只有一个文件, 并且: read_fileno == written_fileno
// 其中, read_offset在中间
TEST(FailedManagerTest, OnlyOne_RD_EQ_WR_offset1) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 13001;

    // 保存json文件
    SaveJson(init_fileno /* read_fileno */, offset_arr[0] /* read_offset */);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    for (int idx = 1; idx < kInitNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(rd_item, item_arr[idx]));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    for (int idx = 0; idx < 10; ++idx) {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 列表只有一个文件, 并且: read_fileno == written_fileno
// 其中, read_offset在后面
TEST(FailedManagerTest, OnlyOne_RD_EQ_WR_offset2) {
    // 先提前写入一些数据
    uint32_t init_fileno = 0;
    const int kInitNum   = 5;
    xxx::logutil::WalOutput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    uint64_t ptr_arr[] = {10000, 13, 9910, 13000, 8000};
    InitWritten_SpecifyPtr(init_fileno, item_arr, kInitNum, offset_arr,
                           ptr_arr);
    uint64_t replay_ptr = 13001;

    // 保存json文件
    SaveJson(init_fileno /* read_fileno */,
             offset_arr[kInitNum - 1] /* read_offset */);

    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, replay_ptr, LogCB);

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }

    for (int idx = 0; idx < 10; ++idx) {
        // 写
        xxx::logutil::WalOutput wr_item = GenItem();
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // EOF
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<FailedManager>::instance().Next(&item)));
    }
}

// 自动写入下个文件: 能写能读
TEST(FailedManagerTest, NextFile_RW) {
    // 提前创建指定大小的文件
    uint32_t init_fileno = 0;
    uint32_t file_size   = 4UL * 1024 * 1024 * 1024 - 1UL * 1024 * 1024 + 1;
    InitWritten_FileSize(init_fileno, static_cast<off_t>(file_size));

    // 保存json文件
    SaveJson(init_fileno /* read_fileno */, file_size /* read_offset */);
    // 初始化
    Singleton<FailedManager>::instance().Init(failed_dir_, 0 /*replay_ptr*/,
                                              LogCB);

    // 使得写满当前文件从而产生下一个文件
    for (int idx = 0; idx < 1024; ++idx) {
        // 写
        xxx::logutil::WalOutput wr_item = GenBigItem(1024);
        ASSERT_OK(Singleton<FailedManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<FailedManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno + 1)));
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
