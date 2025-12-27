// Author: Larry Meng
//
// Endian-neutral encoding:
// * Fixed-length numbers are encoded with least-significant byte first
// * In addition we support variable length "varint" encoding
// * Strings are encoded prefixed by their length in varint format

#ifndef xxx_LOGUTIL_CODING_H_
#define xxx_LOGUTIL_CODING_H_

#include <stdint.h>
#include <string.h>

namespace logutil {
namespace port {
// 利用gcc预定义宏判断大小端(Endian)
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
static const bool kLittleEndian = true;  // 小端
#else
static const bool kLittleEndian = false;  // 大端
#endif
}  // namespace port

// Lower-level versions of Put... that write directly into a character buffer
// REQUIRES: dst has enough space for the value being written
void EncodeFixed32(char* dst, uint32_t value);
void EncodeFixed64(char* dst, uint64_t value);

// Lower-level versions of Get... that read directly from a character buffer
// without any bounds checking.

inline uint32_t DecodeFixed32(const char* ptr) {
    if (port::kLittleEndian) {  // 如果是小端, 直接内存复制即可.
        // Load the raw bytes
        uint32_t result;
        memcpy(&result, ptr,
               sizeof(result));  // gcc optimizes this to a plain load
        return result;
    } else {  // 如果是大端, 则需要一个一个字节的复制.
        return (
            (static_cast<uint32_t>(static_cast<unsigned char>(ptr[0]))) |
            (static_cast<uint32_t>(static_cast<unsigned char>(ptr[1])) << 8) |
            (static_cast<uint32_t>(static_cast<unsigned char>(ptr[2])) << 16) |
            (static_cast<uint32_t>(static_cast<unsigned char>(ptr[3])) << 24));
    }
}

inline uint64_t DecodeFixed64(const char* ptr) {
    if (port::kLittleEndian) {
        // Load the raw bytes
        uint64_t result;
        memcpy(&result, ptr,
               sizeof(result));  // gcc optimizes this to a plain load
        return result;
    } else {
        uint64_t lo = DecodeFixed32(ptr);
        uint64_t hi = DecodeFixed32(ptr + 4);
        return (hi << 32) | lo;
    }
}

}  // namespace logutil

#endif  // xxx_LOGUTIL_CODING_H_
