// Author: Larry Meng
//
// A file abstraction for sequential writing.

#ifndef xxx_LOGUTIL_WRITER_H_
#define xxx_LOGUTIL_WRITER_H_

#include "logutil/slice.h"
#include "logutil/status.h"

namespace logutil {

class Writer {
 public:
    // 添加一条消息
    virtual Status AddRecord(const Slice& slice) = 0;
    // 上条消息的偏移
    virtual uint64_t LastRecordOffset() = 0;
    // 上条消息结束的偏移
    virtual uint64_t LastRecordEndOffset() = 0;
    // 预估一条消息最多会占用多大体积
    virtual uint64_t EstimateMaxSize(const Slice& slice) const = 0;

    virtual ~Writer() = 0;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_WRITER_H_

