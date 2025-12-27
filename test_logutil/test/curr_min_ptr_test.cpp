// Author: Larry Meng

#include <logutil/curr_min_ptr.h>
#include <logutil/singleton.h>
#include <logutil/util.h>

#include <boost/smart_ptr.hpp>
#include <boost/filesystem.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

#define FILENAME "min_ptr.txt"
#define BACKUP_FILENAME "min_ptr_backup.txt"

class CurrMinPtrTest {
 public:
    CurrMinPtrTest() : dir_(""), rnd_(test::RandomSeed()) {
        // 目标目录
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        dir_ = test_dir + "/min_ptr";
        // 先删除目录
        boost::filesystem::remove_all(dir_);
        ASSERT_TRUE(!PosixFile::DirExists(dir_));
    }

    ~CurrMinPtrTest() {}

    std::string MakeFileName(const char* sz_file) {
        char sz_filename[100];
        snprintf(sz_filename, sizeof(sz_filename), "%s/%s", dir_.c_str(),
                 sz_file);
        return sz_filename;
    }

    // 提前将指定数值写入指定的文件
    void InitWritten(const char* sz_file, uint64_t min_ptr) {
        // 先创建目录
        PosixFile::CreateDir(dir_);

        // 文件名
        std::string filename = MakeFileName(sz_file);

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);

        char sz_buf[100];
        snprintf(sz_buf, sizeof(sz_buf), "%lu", min_ptr);
        dest.Append(Slice(sz_buf));

        dest.Close();
    }

 protected:
    std::string dir_;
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
TEST(CurrMinPtrTest, Empty) {
    // 初始化
    Singleton<CurrMinPtr>::instance().Init(dir_, LogCB);

    // 读
    {
        ASSERT_EQ(static_cast<uint64_t>(0),
                  Singleton<CurrMinPtr>::instance().Get());
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
    }

    // 存
    {
        uint64_t curr_min_ptr = 10001;
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }

    // 存不同的值
    {
        uint64_t curr_min_ptr = 10003;
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }
}

// 读上次的值: 文件存在
TEST(CurrMinPtrTest, Exist_0) {
    uint64_t min_ptr = ToPtr(11, 30001);

    // 提前将指定数值写入文件
    InitWritten(FILENAME, min_ptr);
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));

    // 初始化
    Singleton<CurrMinPtr>::instance().Init(dir_, LogCB);

    // 读
    { ASSERT_EQ(min_ptr, Singleton<CurrMinPtr>::instance().Get()); }

    // 存不同的值
    {
        uint64_t curr_min_ptr = ToPtr(13, 0);
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }
}

// 读上次的值: 文件不存在, 但备份文件存在.
TEST(CurrMinPtrTest, Exist_1) {
    uint64_t min_ptr = ToPtr(11, 30001);

    // 提前将指定数值写入文件
    InitWritten(BACKUP_FILENAME, min_ptr);
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(FILENAME)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));

    // 初始化
    Singleton<CurrMinPtr>::instance().Init(dir_, LogCB);

    // 读
    { ASSERT_EQ(min_ptr, Singleton<CurrMinPtr>::instance().Get()); }

    // 存不同的值
    {
        uint64_t curr_min_ptr = ToPtr(13, 0);
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }
}

// 读上次的值: 文件存在, 并且备份文件存在.
TEST(CurrMinPtrTest, Exist_2) {
    uint64_t min_ptr = ToPtr(11, 30001);

    // 提前将指定数值写入文件
    InitWritten(FILENAME, min_ptr);
    InitWritten(BACKUP_FILENAME, min_ptr - 1);
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));

    // 初始化
    Singleton<CurrMinPtr>::instance().Init(dir_, LogCB);

    // 读
    { ASSERT_EQ(min_ptr, Singleton<CurrMinPtr>::instance().Get()); }

    // 存不同的值
    {
        uint64_t curr_min_ptr = ToPtr(13, 0);
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }
}

// 读上次的值: 文件存在, 并且备份文件存在.
// 但文件存储值为0
TEST(CurrMinPtrTest, Exist_3) {
    uint64_t min_ptr = ToPtr(11, 30001);

    // 提前将指定数值写入文件
    InitWritten(FILENAME, 0);
    InitWritten(BACKUP_FILENAME, min_ptr);
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));

    // 初始化
    Singleton<CurrMinPtr>::instance().Init(dir_, LogCB);

    // 读
    { ASSERT_EQ(min_ptr, Singleton<CurrMinPtr>::instance().Get()); }

    // 存不同的值
    {
        uint64_t curr_min_ptr = ToPtr(13, 0);
        ASSERT_OK(Singleton<CurrMinPtr>::instance().Save(curr_min_ptr));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(FILENAME)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(BACKUP_FILENAME)));
        ASSERT_EQ(curr_min_ptr, Singleton<CurrMinPtr>::instance().Get());
    }
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
