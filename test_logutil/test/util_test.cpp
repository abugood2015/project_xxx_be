// Author: Larry Meng

// #include <stdio.h>

#include <logutil/posix_file.h>
#include <logutil/util.h>

#include <boost/filesystem.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

class UtilTest {};

// 检查文件是否有序
TEST(UtilTest, SortedFile) {
    std::string test_dir;
    ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
    test_dir = test_dir + "/util_test";

    {
        boost::filesystem::remove_all(test_dir);
        ASSERT_OK(PosixFile::CreateDir(test_dir));
    }

    const std::string kPrefix("wal");

    std::vector<std::string> filename_vec;
    for (int idx = 0; idx < 114; ++idx) {
        char buf[100];
        snprintf(buf, sizeof(buf), "%s/%s.%d", test_dir.c_str(),
                 kPrefix.c_str(), idx);
        filename_vec.push_back(buf);

        int fd;
        char dir_buf[200];
        // snprintf(dir_buf, sizeof(dir_buf), "%s/%s", test_dir.c_str(), buf);
        snprintf(dir_buf, sizeof(dir_buf), "%s", buf);
        ASSERT_OK(PosixFile::TruncOpen(dir_buf, &fd));
    }

    VectorLog log_vec;
    ASSERT_OK(GetSortedFile(test_dir, kPrefix.c_str(), &log_vec));
    ASSERT_EQ(filename_vec.size(), log_vec.size());
    const int kLen = filename_vec.size();
    for (int idx = 0; idx < kLen; ++idx) {
        ASSERT_EQ(static_cast<uint32_t>(idx), log_vec[idx].FileNo());
        ASSERT_EQ(filename_vec[idx], log_vec[idx].FileName());
        // printf("%s -> %u\n", log_vec[idx].FileName().c_str(),
        //        log_vec[idx].FileNo());
    }
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
