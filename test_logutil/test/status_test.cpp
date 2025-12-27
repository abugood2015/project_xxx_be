// Author: Larry Meng

#include <logutil/slice.h>
#include <logutil/status.h>

#include <utility>

#include "testharness.h"

namespace logutil {

TEST(Status, OperatorConstructor) {
    {
        Status ok  = Status::OK();
        Status ok2 = ok;

        ASSERT_TRUE(ok2.ok());
    }

    {
        Status status  = Status::NotFound("custom NotFound status message");
        Status status2 = status;

        ASSERT_TRUE(status2.IsNotFound());
        ASSERT_EQ("NotFound: custom NotFound status message",
                  status2.ToString());
    }
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
