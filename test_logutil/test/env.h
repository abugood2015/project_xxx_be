// Author: Larry Meng

#ifndef xxx_LOGUTIL_TEST_ENV_H_
#define xxx_LOGUTIL_TEST_ENV_H_

#include <logutil/status.h>

#include <string>

namespace logutil {
namespace test {

class Env {
 public:
    // Create the specified directory.
    static Status CreateDir(const std::string& dirname);

    // *path is set to a temporary directory that can be used for testing. It
    // may or may not have just been created. The directory may or may not
    // differ between runs of the same process, but subsequent calls will return
    // the same directory.
    static Status GetTestDirectory(std::string* path);
};

}  // namespace test
}  // namespace logutil

#endif  // xxx_LOGUTIL_TEST_ENV_H_
