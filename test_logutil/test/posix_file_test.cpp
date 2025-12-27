// Author: Larry Meng

#include <logutil/slice.h>
#include <logutil/status.h>
#include <logutil/posix_file.h>

#include "env.h"
#include "random.h"
#include "testharness.h"

namespace logutil {

class PosixFileTest {};

TEST(PosixFileTest, TestOpenNonExistentFile) {
    std::string test_dir;
    ASSERT_OK(test::Env::GetTestDirectory(&test_dir));

    std::string non_existent_file = test_dir + "/non_existent_file";
    ASSERT_TRUE(!PosixFile::FileExists(non_existent_file));

    int fd;
    // 注意: 只能测只读的!
    Status status = PosixFile::ReadOpen(non_existent_file, &fd);
    ASSERT_TRUE(status.IsNotFound());
}

TEST(PosixFileTest, TestAppendFile) {
    std::string test_dir;
    ASSERT_OK(test::Env::GetTestDirectory(&test_dir));

    // 先删除文件
    std::string test_file_name = test_dir + "/append_file.txt";
    PosixFile::DeleteFile(test_file_name);
    ASSERT_TRUE(!PosixFile::FileExists(test_file_name));

    test::Random rnd(test::RandomSeed());
    std::string data;
    uint64_t filesize = 0UL;

    // 多次打开文件
    for (int file_idx = 0; file_idx < 2; ++file_idx) {
        int fd;
        ASSERT_OK(PosixFile::AppendOpen(test_file_name, &fd));
        PosixFile writable_file(test_file_name, fd);

        // 多次追加文件
        for (int cnt = 0; cnt < 3; ++cnt) {
            // 添加一段随机字符串
            int len =
                rnd.Skewed(18);  // Up to 2^18 - 1, but typically much smaller
            std::string r;
            test::RandomString(&rnd, len, &r);
            ASSERT_OK(writable_file.Append(r));

            filesize += len;
            data += r;
        }  // for
        // 刷缓存
        ASSERT_OK(writable_file.Flush());

        ASSERT_EQ(filesize, PosixFile::GetFileSize(test_file_name));
        ASSERT_OK(writable_file.Close());
    }  // for

    // 读
    {
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name, &fd));
        PosixFile readable_file(test_file_name, fd);

        Slice read;
        std::string scratch;
        scratch.resize(data.size());
        ASSERT_OK(
            readable_file.SequentialRead(data.size(), &read, &scratch[0]));
        ASSERT_EQ(scratch, data);
    }
}

TEST(PosixFileTest, TestTruncFile) {
    std::string test_dir;
    ASSERT_OK(test::Env::GetTestDirectory(&test_dir));

    std::string test_file_name = test_dir + "/trunc_file.txt";

    test::Random rnd(test::RandomSeed());
    std::string data;

    // 多次打开文件
    for (int file_idx = 0; file_idx < 83; ++file_idx) {
        int fd;
        ASSERT_OK(PosixFile::TruncOpen(test_file_name, &fd));
        PosixFile writable_file(test_file_name, fd);

        data.clear();
        uint64_t filesize = 0UL;
        // 多次追加文件
        for (int cnt = 0; cnt < 3; ++cnt) {
            // 添加一段随机字符串
            int len =
                rnd.Skewed(18);  // Up to 2^18 - 1, but typically much smaller
            std::string r;
            test::RandomString(&rnd, len, &r);
            ASSERT_OK(writable_file.Append(r));

            filesize += len;
            data += r;
        }  // for
        // 刷缓存
        ASSERT_OK(writable_file.Flush());

        ASSERT_EQ(filesize, PosixFile::GetFileSize(test_file_name));
        ASSERT_OK(writable_file.Close());
    }  // for

    // 读
    {
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(test_file_name, &fd));
        PosixFile readable_file(test_file_name, fd);

        Slice read;
        std::string scratch;
        scratch.resize(data.size());
        ASSERT_OK(
            readable_file.SequentialRead(data.size(), &read, &scratch[0]));
        ASSERT_EQ(scratch, data);
    }
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
