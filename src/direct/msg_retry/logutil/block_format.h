// Author: Larry Meng
//
// 分块(block)存储, 每个block大小固定为32KB,
// 每个block包含一个或者多个记录(Record).
// 如果一个特定的记录不能完全适配剩余的空间, 那么就会将剩余的空间补零.
//        +-----+-------------+--+----+----------+------+-- ... ----+
//  File  | r0  |        r1   |P | r2 |    r3    |  r4  |           |
//        +-----+-------------+--+----+----------+------+-- ... ----+
//        <--- kBlockSize ------>|<-- kBlockSize ------>|
//
//   rn = variable size records
//   P  = Padding
//
// 记录格式:
// +---------+-----------+-----------+--- ... ---+
// |CRC (4B) | Size (2B) | Type (1B) | Payload   |
// +---------+-----------+-----------+--- ... ---+
//
// CRC = 32bit hash computed over the payload using CRC
// Size = Length of the payload data
// Type = Type of record
//        (kZeroType, kFullType, kFirstType, kLastType, kMiddleType )
//        The type is used to group a bunch of records together to represent
//        blocks that are larger than kBlockSize
// Payload = Byte stream as long as specified by the payload size
//
// 分块设计的好处:
// 1) 如果某个记录损坏了(如crc校验失败),
// 则只需要跳到下一个block去找到head或full的record即可开始下一个record的读取,
// 跳过坏记录很简单. 而对于不分block的(length,data)*简单格式,
// 如果中间某个length错了, 则其后整个文件的内容都不可信了.
// 2) 大记录读写无需添加外信息或buffer.
// 3) 一次读取一个Block, 减少文件IO.

#ifndef xxx_LOGUTIL_BLOCK_FORMAT_H_
#define xxx_LOGUTIL_BLOCK_FORMAT_H_

namespace logutil {

enum RecordType {
    // Zero is reserved for preallocated files
    kZeroType = 0,

    kFullType = 1,

    // For fragments
    kFirstType  = 2,
    kMiddleType = 3,
    kLastType   = 4
};
static const int kMaxRecordType = kLastType;

// 32KB
static const int kBlockSize = 32768;

// Header is checksum (4 bytes), length (2 bytes), type (1 byte).
static const int kHeaderSize = 4 + 2 + 1;

// 物理记录消息体最大长度
static const int kPhysicalMaxSize = kBlockSize - kHeaderSize;

}  // namespace logutil

#endif  // xxx_LOGUTIL_BLOCK_FORMAT_H_
