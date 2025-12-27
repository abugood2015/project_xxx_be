// Author: Larry Meng

// 迫使off_t(`lseek`参数)为64位
#define _FILE_OFFSET_BITS 64
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>

#include <logutil/coding.h>
#include <logutil/singleton.h>
#include <logutil/succ_manager.h>
#include <logutil/util.h>

#include <boost/smart_ptr.hpp>
#include <boost/filesystem.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

#define FILE_PREFIX "succ"

class SuccManagerTest {
 public:
    SuccManagerTest()
        : succ_dir_("")
        , rnd_(test::RandomSeed())
        , source_(NULL)
        , reader_(NULL) {
        // 目标目录
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        succ_dir_ = test_dir + "/succ";
        // 先删除目录
        boost::filesystem::remove_all(succ_dir_);
        ASSERT_TRUE(!PosixFile::DirExists(succ_dir_));
    }

    ~SuccManagerTest() {}

    std::string MakeFileName(uint32_t fileno) {
        char sz_filename[100];
        snprintf(sz_filename, sizeof(sz_filename), "%s/%s.%u",
                 succ_dir_.c_str(), FILE_PREFIX, fileno);
        return sz_filename;
    }

    // 打开
    void OpenForRead(uint32_t fileno, uint64_t initial_offset = 0) {
        if (NULL != source_) {
            source_->Close();
            delete source_;
            source_ = NULL;
        }
        if (NULL != reader_) {
            delete reader_;
        }

        std::string filename = MakeFileName(fileno);
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(filename, &fd));
        source_ = new PosixFile(filename, fd);
        reader_ = new FixedReader<uint64_t, sizeof(uint64_t)>(source_,
                                                              initial_offset);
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

    // 生成一个随机值
    uint64_t GenPtr() {
        return ((uint64_t)(rnd_.Next())) << 32 | (rnd_.Next());
    }

    // 事先写入一些数据
    void InitFile(uint32_t fileno, uint64_t arr[], int num) {
        // 先创建目录
        PosixFile::CreateDir(succ_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        FixedWriter<uint64_t, sizeof(uint64_t)> writer(&dest);

        for (int idx = 0; idx < num; ++idx) {
            char buf[8];
            EncodeFixed64(buf, arr[idx]);
            writer.AddRecord(Slice(buf, 8));
        }

        dest.Close();
    }

    // 写满一个文件
    void FillFullFile(uint32_t fileno, uint64_t max_ptr) {
        // 先创建目录
        PosixFile::CreateDir(succ_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        // const uint64_t kMaxFileSize = 4 * 1024 * 1024;
        const uint64_t kMaxFileSize = 10 * 1024 * 1024;
        const int kMaxItemNum       = kMaxFileSize / 8;

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        FixedWriter<uint64_t, sizeof(uint64_t)> writer(&dest);

        FilePtr max_fp = FromPtr(max_ptr);

        unsigned int seed = (unsigned int)time(0);
        for (int idx = 0; idx < kMaxItemNum; ++idx) {
            char buf[8];
            // 随机值: [1, max_ptr]
            // ~~: rand_r() 返回类型是int
            uint32_t rnd_fileno = rand_r(&seed) % (max_fp.fileno + 1);
            uint32_t rnd_offset = rand_r(&seed);
            if (max_fp.fileno == rnd_fileno) {
                rnd_offset = rand_r(&seed) % (max_fp.offset + 1);
            }
            uint64_t rnd = ToPtr(rnd_fileno, rnd_offset);
            EncodeFixed64(buf, rnd);
            writer.AddRecord(Slice(buf, 8));
        }

        dest.Close();
    }
    // 写满一个文件
    void FillFullFile_Ext(uint32_t fileno, uint64_t max_ptr, uint64_t val_1,
                          uint64_t val_2) {
        // 先创建目录
        PosixFile::CreateDir(succ_dir_);

        // 文件名
        std::string filename = MakeFileName(fileno);

        // const uint64_t kMaxFileSize = 4 * 1024 * 1024;
        const uint64_t kMaxFileSize = 10 * 1024 * 1024;
        const int kMaxItemNum       = kMaxFileSize / 8;

        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        FixedWriter<uint64_t, sizeof(uint64_t)> writer(&dest);

        // 写在文件的开头
        {
            char buf[8];
            EncodeFixed64(buf, val_1);
            writer.AddRecord(Slice(buf, 8));
        }

        FilePtr max_fp = FromPtr(max_ptr);

        unsigned int seed = (unsigned int)time(0);
        for (int idx = 2; idx < kMaxItemNum; ++idx) {
            // 随机值: [1, max_ptr]
            // ~~: rand_r() 返回类型是int
            uint32_t rnd_fileno = rand_r(&seed) % (max_fp.fileno + 1);
            uint32_t rnd_offset = rand_r(&seed);
            if (max_fp.fileno == rnd_fileno) {
                rnd_offset = rand_r(&seed) % (max_fp.offset + 1);
            }
            uint64_t rnd = ToPtr(rnd_fileno, rnd_offset);
            char buf[8];
            EncodeFixed64(buf, rnd);
            writer.AddRecord(Slice(buf, 8));
        }

        // 写在文件的末尾
        {
            char buf[8];
            EncodeFixed64(buf, val_2);
            writer.AddRecord(Slice(buf, 8));
        }

        dest.Close();
    }

 protected:
    std::string succ_dir_;
    test::Random rnd_;

    PosixFile* source_;
    FixedReader<uint64_t, sizeof(uint64_t)>* reader_;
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
TEST(SuccManagerTest, Empty) {
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    // 初始化
    Singleton<SuccManager>::instance().Init(succ_dir_, 0 /*replay_ptr*/,
                                            &succ_dict, LogCB);
    ASSERT_TRUE(succ_dict.empty());

    // succ.0存在
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(1)));

    OpenForRead(0 /*fileno*/, 0 /*initial_offset*/);
    bool eof;

    for (int idx = 0; idx < 1000; ++idx) {
        // 写
        uint64_t wr_ptr = GenPtr();
        ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(wr_ptr));
        // 读
        ASSERT_EQ(wr_ptr, Read(&eof));
    }

    std::vector<uint64_t> vec;
    // 多次写
    for (int idx = 0; idx < 1000; ++idx) {
        uint64_t wr_ptr = GenPtr();
        ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(wr_ptr));
        vec.push_back(wr_ptr);
    }
    // 多次读
    for (int idx = 0; idx < 1000; ++idx) {
        ASSERT_EQ(vec[idx], Read(&eof));
    }

    // EOF
    {
        eof = false;
        Read(&eof);
        ASSERT_TRUE(eof);
    }
}

// 文件为空
TEST(SuccManagerTest, Empty_File) {
    // 先创建目录和文件
    {
        // 先创建目录
        PosixFile::CreateDir(succ_dir_);
        // 文件名
        std::string filename = MakeFileName(0);
        int fd;
        ASSERT_OK(PosixFile::TruncOpen(filename, &fd));
        PosixFile dest(filename, fd);
        dest.Close();

        // succ.0存在
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(0)));
    }
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    // 初始化
    Singleton<SuccManager>::instance().Init(succ_dir_, 0 /*replay_ptr*/,
                                            &succ_dict, LogCB);
}

// 列表只有一个文件: replay_ptr是最小的
TEST(SuccManagerTest, OnlyOne_0) {
    uint32_t initial_fileno = 0;
    uint64_t replay_ptr     = 9;

    uint64_t arr[10] = {ToPtr(0, replay_ptr + 1),
                        ToPtr(1, 100),
                        ToPtr(0, 100),
                        ToPtr(1, 17),
                        ToPtr(10, 10),
                        ToPtr(7, 3),
                        ToPtr(10, 1111),
                        ToPtr(7, 31),
                        ToPtr(11, 111),
                        ToPtr(12, 100)};
    InitFile(initial_fileno, arr, sizeof(arr) / sizeof(*arr));

    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    // 初始化
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);
    ASSERT_EQ(6, static_cast<int>(succ_dict.size()));
    {  // fileno = 0
        const int kIdx = 0;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(replay_ptr + 1, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() !=
                    succ_dict[kIdx].find(replay_ptr + 1));
        // ASSERT_EQ(100, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(100));
    }
    {  // fileno = 1
        const int kIdx = 1;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(100, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(100));
        // ASSERT_EQ(17, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(17));
    }
    {  // fileno = 7
        const int kIdx = 7;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(3, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(3));
        // ASSERT_EQ(31, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(31));
    }
    {  // fileno = 10
        const int kIdx = 10;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(10, succ_dict[kIdx][0]);
        // ASSERT_EQ(1111, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(10));
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(1111));
    }
    {  // fileno = 11
        const int kIdx = 11;
        ASSERT_EQ(1, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(111, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(111));
    }
    {  // fileno = 12
        const int kIdx = 12;
        ASSERT_EQ(1, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(100, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(100));
    }

    // succ.0存在
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno + 1)));

    OpenForRead(initial_fileno, 0 /*initial_offset*/);
    bool eof;

    for (int idx = 0; idx < 10; ++idx) {
        // 读
        ASSERT_EQ(arr[idx], Read(&eof));
    }

    std::vector<uint64_t> vec;
    // 多次写
    for (int idx = 0; idx < 1000; ++idx) {
        uint64_t wr_ptr = GenPtr();
        ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(wr_ptr));
        vec.push_back(wr_ptr);
    }
    // 多次读
    for (int idx = 0; idx < 1000; ++idx) {
        ASSERT_EQ(vec[idx], Read(&eof));
    }

    // EOF
    {
        eof = false;
        Read(&eof);
        ASSERT_TRUE(eof);
    }
}

// 列表只有一个文件: replay_ptr在中间
TEST(SuccManagerTest, OnlyOne_1) {
    uint32_t initial_fileno = 1;
    uint64_t replay_ptr     = ToPtr(1, 100);

    uint64_t arr[10] = {ToPtr(0, replay_ptr + 1),
                        ToPtr(1, 100),
                        ToPtr(0, 100),
                        ToPtr(1, 17),
                        ToPtr(10, 10),
                        ToPtr(7, 3),
                        ToPtr(10, 1111),
                        ToPtr(7, 31),
                        ToPtr(11, 111),
                        ToPtr(12, 100)};
    InitFile(initial_fileno, arr, sizeof(arr) / sizeof(*arr));

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);
    ASSERT_EQ(4, static_cast<int>(succ_dict.size()));
    {  // fileno = 7
        const int kIdx = 7;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(3, succ_dict[kIdx][0]);
        // ASSERT_EQ(31, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(3));
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(31));
    }
    {  // fileno = 10
        const int kIdx = 10;
        ASSERT_EQ(2, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(10, succ_dict[kIdx][0]);
        // ASSERT_EQ(1111, succ_dict[kIdx][1]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(10));
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(1111));
    }
    {  // fileno = 11
        const int kIdx = 11;
        ASSERT_EQ(1, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(111, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(111));
    }
    {  // fileno = 12
        const int kIdx = 12;
        ASSERT_EQ(1, static_cast<int>(succ_dict[kIdx].size()));
        // ASSERT_EQ(100, succ_dict[kIdx][0]);
        ASSERT_TRUE(succ_dict[kIdx].end() != succ_dict[kIdx].find(100));
    }

    // succ.0存在
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno - 1)));

    OpenForRead(initial_fileno, 0 /*initial_offset*/);
    bool eof;

    for (int idx = 0; idx < 10; ++idx) {
        // 读
        ASSERT_EQ(arr[idx], Read(&eof));
    }

    std::vector<uint64_t> vec;
    // 多次写
    for (int idx = 0; idx < 1000; ++idx) {
        uint64_t wr_ptr = GenPtr();
        ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(wr_ptr));
        vec.push_back(wr_ptr);
    }
    // 多次读
    for (int idx = 0; idx < 1000; ++idx) {
        ASSERT_EQ(vec[idx], Read(&eof));
    }

    // EOF
    {
        eof = false;
        Read(&eof);
        ASSERT_TRUE(eof);
    }
}

// 列表只有一个文件: replay_ptr在最后
TEST(SuccManagerTest, OnlyOne_2) {
    uint32_t initial_fileno = 2;
    uint64_t replay_ptr     = ToPtr(12, 100);

    uint64_t arr[10] = {ToPtr(0, replay_ptr + 1),
                        ToPtr(1, 100),
                        ToPtr(0, 100),
                        ToPtr(12, 100),
                        ToPtr(1, 17),
                        ToPtr(10, 10),
                        ToPtr(7, 3),
                        ToPtr(10, 1111),
                        ToPtr(7, 31),
                        ToPtr(11, 111)};
    InitFile(initial_fileno, arr, sizeof(arr) / sizeof(*arr));

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);
    ASSERT_EQ(0, static_cast<int>(succ_dict.size()));

    // succ.0存在
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno - 1)));
}

// 测试: 写满自动生成第二个文件
TEST(SuccManagerTest, FillFull) {
    uint32_t initial_fileno = 3;
    uint64_t max_ptr        = ToPtr(111, 1000001);
    uint64_t replay_ptr     = max_ptr;
    // 写满一个文件
    FillFullFile(initial_fileno, max_ptr);

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno + 1)));

    // 写
    ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(GenPtr()));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno + 1)));
}

// 列表有多个文件: max_ptr <= replay_ptr
TEST(SuccManagerTest, MultiFile_0) {
    uint32_t initial_fileno_0 = 0;
    uint32_t initial_fileno_1 = 1;
    uint64_t max_ptr          = ToPtr(111, 1000001);
    uint64_t replay_ptr       = max_ptr;
    // 写满一个文件
    FillFullFile(initial_fileno_0, max_ptr);
    // 再写第二个文件
    uint64_t arr[1] = {max_ptr + 1};
    InitFile(initial_fileno_1, arr, sizeof(arr) / sizeof(*arr));

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);

    // 第一个文件被删除
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));

    // 保存了第二个文件的内容: 只有一个.
    ASSERT_EQ(1, static_cast<int>(succ_dict.size()));
}

// 列表有多个文件: max_ptr > replay_ptr
TEST(SuccManagerTest, MultiFile_1) {
    uint32_t initial_fileno_0 = 0;
    uint32_t initial_fileno_1 = 1;
    uint64_t max_ptr          = ToPtr(111, 1000001);
    uint64_t replay_ptr       = max_ptr - 10000;
    // 写在文件的开头, 确保>replay_ptr, 并且是不同的fileno(方便测试).
    uint64_t val_1 = ToPtr(112, 1);
    // 写在文件的末尾, 确保>replay_ptr, 并且是不同的fileno(方便测试).
    uint64_t val_2 = ToPtr(113, 1);
    // 写满一个文件
    FillFullFile_Ext(initial_fileno_0, max_ptr, val_1, val_2);
    // 再写第二个文件
    uint64_t arr[1] = {replay_ptr + 1};
    InitFile(initial_fileno_1, arr, sizeof(arr) / sizeof(*arr));

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);

    // 第一个文件被保留
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));

    // 肯定包含: 第一个文件的头和尾、第二个文件的唯一数据.
    ASSERT_GE(static_cast<int>(succ_dict.size()), 3);
}

// 测试CheckPoint
TEST(SuccManagerTest, CheckPoint) {
    uint32_t initial_fileno_0 = 0;
    uint32_t initial_fileno_1 = 1;
    uint32_t initial_fileno_2 = 2;
    uint32_t initial_fileno_3 = 3;

    uint64_t max_ptr_0 = ToPtr(8, 1);
    uint64_t max_ptr_1 = ToPtr(11, 1);
    uint64_t max_ptr_2 = ToPtr(21, 1);

    // 写满第一个文件
    FillFullFile_Ext(initial_fileno_0, ToPtr(7, 10000000), ToPtr(7, 1),
                     max_ptr_0);
    // 写满第二个文件
    FillFullFile_Ext(initial_fileno_1, ToPtr(10, 10000000), ToPtr(10, 1),
                     max_ptr_1);
    // 写满第三个文件
    FillFullFile_Ext(initial_fileno_2, ToPtr(20, 10000000), ToPtr(20, 1),
                     max_ptr_2);

    // 使得保留这3个文件
    uint64_t replay_ptr = ToPtr(8, 0);

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);

    // 三个文件都存在
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));

    {  // curr_min_ptr < 第一个文件的max_ptr: 三个文件都在.
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_0 - 1);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_0)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
    {  // curr_min_ptr >= 第一个文件的max_ptr: 第一个文件被删除
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_0);
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_0)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
    {  // curr_min_ptr < 第二个文件的max_ptr: 第二个文件存在.
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_1 - 1);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
    {  // curr_min_ptr >= 第二个文件的max_ptr: 第二个文件被删除
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_1);
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_1)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
    {  // curr_min_ptr < 第三个文件的max_ptr: 第三个文件存在
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_2 - 1);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
    {  // curr_min_ptr >= 第三个文件的max_ptr:
       // 第三个文件仍然存在(因为还没进入集合)
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_2);
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }

    // 写入数据
    ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(GenPtr()));
    // 写入第四个文件
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_3)));

    {  // curr_min_ptr >= 第三个文件的max_ptr: 第三个文件被删除
        Singleton<SuccManager>::instance().CheckPoint(max_ptr_2);
        ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(initial_fileno_2)));
        ASSERT_TRUE(PosixFile::FileExists(MakeFileName(initial_fileno_3)));
    }
}

// 测试文件号返回0的情况
TEST(SuccManagerTest, FilenoReturnZero) {
    // 先提前写入一些数据到多个文件
    uint32_t init_fileno_0 = std::numeric_limits<uint32_t>::max() - 1;
    uint32_t init_fileno_1 = std::numeric_limits<uint32_t>::max();
    uint32_t init_fileno_2 = 0;
    uint32_t init_fileno_3 = 1;
    uint32_t init_fileno_4 = 2;

    uint64_t max_ptr_0 = ToPtr(104, 1000001);  // 保留
    uint64_t max_ptr_1 = ToPtr(100, 1000001);  // 干掉
    uint64_t max_ptr_2 = ToPtr(101, 1000001);  // 干掉
    uint64_t max_ptr_3 = ToPtr(113, 1000001);
    uint64_t max_ptr_4 = ToPtr(103, 1000001);  // 当前写入的文件号

    uint64_t replay_ptr = max_ptr_4 + 1;

    // 写满文件
    FillFullFile(init_fileno_0, max_ptr_0);
    FillFullFile(init_fileno_1, max_ptr_1);
    FillFullFile(init_fileno_2, max_ptr_2);
    FillFullFile(init_fileno_3, max_ptr_3);

    // 再写第最后那个文件
    uint64_t arr[2] = {13, max_ptr_4};
    InitFile(init_fileno_4, arr, sizeof(arr) / sizeof(*arr));

    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_0)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_1)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_2)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_4)));

    // 初始化
    std::map<uint32_t, std::set<uint32_t> > succ_dict;
    Singleton<SuccManager>::instance().Init(succ_dir_, replay_ptr, &succ_dict,
                                            LogCB);

    // 检查文件的保留情况
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_0)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno_1)));
    ASSERT_TRUE(!PosixFile::FileExists(MakeFileName(init_fileno_2)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_3)));
    ASSERT_TRUE(PosixFile::FileExists(MakeFileName(init_fileno_4)));

    uint64_t size_0_pre = PosixFile::GetFileSize(MakeFileName(init_fileno_0));
    uint64_t size_3_pre = PosixFile::GetFileSize(MakeFileName(init_fileno_3));
    uint64_t size_4_pre = PosixFile::GetFileSize(MakeFileName(init_fileno_4));
    // 写入数据
    ASSERT_OK(Singleton<SuccManager>::instance().AddPtr(GenPtr()));
    uint64_t size_0_after = PosixFile::GetFileSize(MakeFileName(init_fileno_0));
    uint64_t size_3_after = PosixFile::GetFileSize(MakeFileName(init_fileno_3));
    uint64_t size_4_after = PosixFile::GetFileSize(MakeFileName(init_fileno_4));

    ASSERT_EQ(size_0_pre, size_0_after);
    ASSERT_EQ(size_3_pre, size_3_after);
    ASSERT_TRUE(size_4_after > size_4_pre);
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
