// Author: Larry Meng

#include <logutil/coding.h>

#include "testharness.h"

namespace logutil {

class Coding {};

TEST(Coding, Fixed32) {
    for (uint32_t value = 0; value < 100000; ++value) {
        char buf[sizeof(value)];
        // 编码
        EncodeFixed32(buf, value);
        // 解码
        uint32_t actual = DecodeFixed32(buf);
        // 判断是否相等
        ASSERT_EQ(value, actual);
    }
}

TEST(Coding, Fixed64) {
    for (int power = 0; power <= 63; power++) {
        uint64_t value = static_cast<uint64_t>(1) << power;
        for (int plus = -1; plus <= 1; ++plus) {
            char buf[sizeof(value)];
            // 编码
            EncodeFixed64(buf, value + plus);
            // 解码
            uint64_t actual = DecodeFixed64(buf);
            // 判断是否相等
            ASSERT_EQ(value + plus, actual);
        }
    }
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
