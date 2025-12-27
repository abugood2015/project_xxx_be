// Author: Larry Meng

// 迫使off_t(`lseek`参数)为64位
#define _FILE_OFFSET_BITS 64
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>

#include <logutil/singleton.h>
#include <logutil/wal_manager.h>
#include <logutil/util.h>

#include <boost/smart_ptr.hpp>
#include <boost/filesystem.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

#define FILE_PREFIX "wal"

// 构建由`partial_string`组成且长度为n的字符串.
static std::string BigString(const std::string& partial_string, size_t n) {
    std::string result;
    while (result.size() < n) {
        result.append(partial_string);
    }
    result.resize(n);
    return result;
}

class WalManagerTest {
 public:
    WalManagerTest() : wal_dir_(""), rnd_(test::RandomSeed()) {
        // 目标目录
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        wal_dir_ = test_dir + "/wal";
        // 先删除目录
        boost::filesystem::remove_all(wal_dir_);
        ASSERT_TRUE(!PosixFile::DirExists(wal_dir_));
    }

    ~WalManagerTest() {}

    // 生成数据项
    xxx::logutil::WalInput GenItem() {
        xxx::logutil::WalInput item;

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

        return item;
    }
    // 生成大的数据项
    xxx::logutil::WalInput GenBigItem(int len) {
        xxx::logutil::WalInput item;

        {
            // Up to 2^6 - 1, but typically much smaller
            int len = 3 + rnd_.Skewed(8);
            std::string topic;
            test::RandomString(&rnd_, len, &topic);
            item.set_topic(topic);
        }

        item.set_payload(BigString("bigstring", len));

        return item;
    }

    // 判断item是否一样
    static bool JudgeItem(const xxx::logutil::WalInput& item1,
                          const xxx::logutil::WalOutput& item2) {
        if (item1.topic() == item2.topic() &&
            item1.payload() == item2.payload()) {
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
    void PrintItem(const xxx::logutil::WalInput& item) {
        printf("topic: %s\n", item.topic().c_str());
        printf("payload: %s\n", item.payload().c_str());
        // printf("ptr: %lu\n\n", item.ptr());
    }

    // 提前将指定数量的item写入指定的文件
    uint32_t InitWritten(uint32_t fileno, xxx::logutil::WalInput arr[],
                         int num, uint32_t offset_arr[]) {
        // 先创建目录
        PosixFile::CreateDir(wal_dir_);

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
    // 提前创建指定大小的文件
    void InitWritten_FileSize(uint32_t fileno, off_t file_size) {
        // 先创建目录
        PosixFile::CreateDir(wal_dir_);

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
        snprintf(sz_filename, sizeof(sz_filename), "%s/%s.%u", wal_dir_.c_str(),
                 FILE_PREFIX, fileno);
        return sz_filename;
    }

 protected:
    std::string wal_dir_;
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

SyncFile sync;
// 列表为空
TEST(WalManagerTest, Empty) {
    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, 0 /*replay_ptr*/,
                                           &succ_dict, NULL, &sync);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        // PrintItem(wr_item);
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item1 = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item1));
        // 写
        xxx::logutil::WalInput wr_item2 = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item2));
        // 读
        xxx::logutil::WalOutput rd_item1;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item1));
        ASSERT_TRUE(JudgeItem(wr_item1, rd_item1));
        // 读
        xxx::logutil::WalOutput rd_item2;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item2));
        ASSERT_TRUE(JudgeItem(wr_item2, rd_item2));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 小于min_fileno
TEST(WalManagerTest, ReplayPtr_ptr0) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_0 - 1, 111);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        for (int idx = 0; idx < kInitNum0; ++idx) {
            xxx::logutil::WalOutput rd_item;
            ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
            ASSERT_TRUE(JudgeItem(item_arr_0[idx], rd_item));
        }
        for (int idx = 0; idx < kInitNum1; ++idx) {
            xxx::logutil::WalOutput rd_item;
            ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
            ASSERT_TRUE(JudgeItem(item_arr_1[idx], rd_item));
        }
        for (int idx = 0; idx < kInitNum2; ++idx) {
            xxx::logutil::WalOutput rd_item;
            ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
            ASSERT_TRUE(JudgeItem(item_arr_2[idx], rd_item));
        }
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 大于min_fileno
TEST(WalManagerTest, ReplayPtr_ptr1) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_1, offset_arr_1[0]);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        for (int idx = 1; idx < kInitNum1; ++idx) {
            xxx::logutil::WalOutput rd_item;
            ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
            ASSERT_TRUE(JudgeItem(item_arr_1[idx], rd_item));
        }
        for (int idx = 0; idx < kInitNum2; ++idx) {
            xxx::logutil::WalOutput rd_item;
            ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
            ASSERT_TRUE(JudgeItem(item_arr_2[idx], rd_item));
        }
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 等于start_written_ptr
TEST(WalManagerTest, ReplayPtr_ptr2) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, offset_arr_2[kInitNum2 - 1]);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 大于start_written_ptr
TEST(WalManagerTest, ReplayPtr_ptr3) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, offset_arr_2[kInitNum2 - 1] + 1);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 刚好只剩一个Item
TEST(WalManagerTest, ReplayPtr_ptr4) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, offset_arr_2[kInitNum2 - 2]);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(item_arr_2[kInitNum2 - 1], rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 模拟没有写全就崩溃的场景.
TEST(WalManagerTest, ReplayPtr_ptr5) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 追加一条不完整的记录, 为了方便操作, 直接追加乱数据.
    {
        std::string filename = MakeFileName(init_fileno_2);
        int fd;
        ASSERT_OK(PosixFile::AppendOpen(filename, &fd));
        PosixFile dest(filename, fd);
        std::string mystr(BigString("abc123", 1024 + 13));
        ASSERT_OK(dest.Append(mystr));
        dest.Close();
    }

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, offset_arr_2[kInitNum2 - 2]);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(item_arr_2[kInitNum2 - 1], rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }

    for (int idx = 0; idx < 100; ++idx) {
        // 写
        xxx::logutil::WalInput wr_item = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 测试replay_ptr: 模拟没有写全就崩溃的场景.
// 先写再读
TEST(WalManagerTest, ReplayPtr_ptr6) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 追加一条不完整的记录, 为了方便操作, 直接追加乱数据.
    {
        std::string filename = MakeFileName(init_fileno_2);
        int fd;
        ASSERT_OK(PosixFile::AppendOpen(filename, &fd));
        PosixFile dest(filename, fd);
        std::string mystr(BigString("abc123", 1024 + 13));
        ASSERT_OK(dest.Append(mystr));
        dest.Close();
    }

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, offset_arr_2[kInitNum2 - 2]);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    const int kNum = 100;
    xxx::logutil::WalInput wr_arr[kNum];
    // 先写
    for (int idx = 0; idx < kNum; ++idx) {
        wr_arr[idx] = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_arr[idx]));
    }

    // 读
    {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(item_arr_2[kInitNum2 - 1], rd_item));
    }
    for (int idx = 0; idx < kNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_arr[idx], rd_item));
    }

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

static void ReadHelper(int start_idx, int end_idx,
                       xxx::logutil::WalInput arr[]) {
    // 读
    for (int idx = start_idx; idx < end_idx; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(WalManagerTest::JudgeItem(arr[idx], rd_item));
    }
}
// 测试succ_dict的过滤
TEST(WalManagerTest, Filter) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 1;
    uint32_t init_fileno_1 = 2;
    uint32_t init_fileno_2 = 3;
    const int kInitNum0 = 100;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 200;
    const int kInitNum2 = 300;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);

    // 要过滤的数据
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    // 第一个文件
    succ_dict[init_fileno_0].insert(offset_arr_0[0]);
    succ_dict[init_fileno_0].insert(offset_arr_0[1]);
    succ_dict[init_fileno_0].insert(offset_arr_0[10]);
    succ_dict[init_fileno_0].insert(offset_arr_0[11]);
    succ_dict[init_fileno_0].insert(offset_arr_0[12]);
    succ_dict[init_fileno_0].insert(offset_arr_0[50]);
    succ_dict[init_fileno_0].insert(offset_arr_0[60]);
    succ_dict[init_fileno_0].insert(offset_arr_0[91]);
    // 第二个文件: 没有要过滤的.
    // 第三个文件
    succ_dict[init_fileno_2].insert(offset_arr_2[30]);
    succ_dict[init_fileno_2].insert(offset_arr_2[40]);
    succ_dict[init_fileno_2].insert(offset_arr_2[200]);
    succ_dict[init_fileno_2].insert(offset_arr_2[201]);
    succ_dict[init_fileno_2].insert(offset_arr_2[kInitNum2 - 1]);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_0, offset_arr_0[0]);
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    // 读
    ReadHelper(2, 10, item_arr_0);
    ReadHelper(13, 50, item_arr_0);
    ReadHelper(51, 60, item_arr_0);
    ReadHelper(61, 91, item_arr_0);
    ReadHelper(92, kInitNum0, item_arr_0);
    ReadHelper(0, kInitNum1, item_arr_1);
    ReadHelper(0, 30, item_arr_2);
    ReadHelper(31, 40, item_arr_2);
    ReadHelper(41, 200, item_arr_2);
    ReadHelper(202, kInitNum2 - 1, item_arr_2);

    // 读
    {
        xxx::logutil::WalOutput item;
        ASSERT_TRUE(!(Singleton<WalManager>::instance().Next(&item)));
    }
}

// 自动写入下个文件: 边写边读
TEST(WalManagerTest, NextFile_RW_0) {
    // 提前创建指定大小的文件
    uint32_t init_fileno = 0;
    uint32_t file_size   = 4UL * 1024 * 1024 * 1024 - 1UL * 1024 * 1024 + 1;
    InitWritten_FileSize(init_fileno, static_cast<off_t>(file_size));

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno, file_size);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno + 1)));

    // 使得写满当前文件从而产生下一个文件
    for (int idx = 0; idx < 1024; ++idx) {
        // 写
        xxx::logutil::WalInput wr_item = GenBigItem(1024);
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_item));
        // 读
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_item, rd_item));
    }

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno + 1)));
}
// 自动写入下个文件: 写完再读
TEST(WalManagerTest, NextFile_RW_1) {
    // 提前创建指定大小的文件
    uint32_t init_fileno = 0;
    uint32_t file_size   = 4UL * 1024 * 1024 * 1024 - 2UL * 1024 * 1024 + 1;
    InitWritten_FileSize(init_fileno, static_cast<off_t>(file_size));

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno, file_size);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno + 1)));

    // 使得写满当前文件从而产生下一个文件
    const int kNum = 2048;
    xxx::logutil::WalInput arr[kNum];
    for (int idx = 0; idx < kNum; ++idx) {
        arr[idx] = GenBigItem(1024);
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(arr[idx]));
    }
    // 读
    for (int idx = 0; idx < kNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(arr[idx], rd_item));
    }

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno + 1)));
}

// 测试CheckPoint: 空目录
TEST(WalManagerTest, CheckPoint_0) {
    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, 0 /*replay_ptr*/,
                                           &succ_dict, LogCB, &sync);

    const int kNum = 1000;
    xxx::logutil::WalInput wr_arr[kNum];
    // 写
    for (int idx = 0; idx < kNum; ++idx) {
        wr_arr[idx] = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_arr[idx]));
    }
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));

    {
        uint64_t curr_min_ptr = ToPtr(0, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(0, 1);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(1, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(1, 1);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    }

    // 还能读
    for (int idx = 0; idx < kNum; ++idx) {
        xxx::logutil::WalOutput rd_item;
        ASSERT_TRUE(Singleton<WalManager>::instance().Next(&rd_item));
        ASSERT_TRUE(JudgeItem(wr_arr[idx], rd_item));
    }
}

// 测试CheckPoint: 单个文件
TEST(WalManagerTest, CheckPoint_1) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno = 101;
    const int kInitNum   = 1000;
    xxx::logutil::WalInput item_arr[kInitNum];
    uint32_t offset_arr[kInitNum];
    InitWritten(init_fileno, item_arr, kInitNum, offset_arr);

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, 0 /*replay_ptr*/,
                                           &succ_dict, LogCB, &sync);

    const int kNum = 1000;
    xxx::logutil::WalInput wr_arr[kNum];
    // 写
    for (int idx = 0; idx < kNum; ++idx) {
        wr_arr[idx] = GenItem();
        ASSERT_OK(Singleton<WalManager>::instance().AddItem(wr_arr[idx]));
    }
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));

    {
        uint64_t curr_min_ptr = ToPtr(0, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(0, 1);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno, 100);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno + 1, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno + 1, 100);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno)));
    }

    // 还能读
    ReadHelper(0, kInitNum, item_arr);
    ReadHelper(0, kNum, wr_arr);
}

// 测试CheckPoint: 多个文件
TEST(WalManagerTest, CheckPoint_2) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = 11;
    uint32_t init_fileno_1 = 12;
    uint32_t init_fileno_2 = 15;
    uint32_t init_fileno_3 = 21;
    const int kInitNum0 = 300;  // 仅用于测试, 实际上单个文件大小接近4GB.
    const int kInitNum1 = 300;
    const int kInitNum2 = 400;
    const int kInitNum3 = 100;
    xxx::logutil::WalInput item_arr_0[kInitNum0];
    xxx::logutil::WalInput item_arr_1[kInitNum1];
    xxx::logutil::WalInput item_arr_2[kInitNum2];
    xxx::logutil::WalInput item_arr_3[kInitNum3];
    uint32_t offset_arr_0[kInitNum0];
    uint32_t offset_arr_1[kInitNum1];
    uint32_t offset_arr_2[kInitNum2];
    uint32_t offset_arr_3[kInitNum3];
    InitWritten(init_fileno_0, item_arr_0, kInitNum0, offset_arr_0);
    InitWritten(init_fileno_1, item_arr_1, kInitNum1, offset_arr_1);
    InitWritten(init_fileno_2, item_arr_2, kInitNum2, offset_arr_2);
    InitWritten(init_fileno_3, item_arr_3, kInitNum3, offset_arr_3);

    // 初始化
    uint64_t replay_ptr = ToPtr(init_fileno_2, 0);
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<WalManager>::instance().Init(wal_dir_, replay_ptr, &succ_dict,
                                           LogCB, &sync);

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_1)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));

    // check_fileno < min_fileno
    {
        uint64_t curr_min_ptr = ToPtr(0, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_0)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }
    // check_fileno == min_fileno
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno_0, 10000);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_0)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }

    // check_fileno < read_fileno
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno_1, 10000);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno_0)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }

    // check_fileno == read_fileno
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno_2, 10000);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }

    // check_fileno == written_fileno
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno_3, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }

    // check_fileno > written_fileno
    {
        uint64_t curr_min_ptr = ToPtr(init_fileno_3 + 1, 0);
        Singleton<WalManager>::instance().CheckPoint(curr_min_ptr);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    }
}
}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
