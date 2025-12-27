// Author: Larry Meng
//
// A file abstraction for sequential reading.

#ifndef xxx_LOGUTIL_READER_H_
#define xxx_LOGUTIL_READER_H_

#include <string>

#include "logutil/slice.h"
#include "logutil/status.h"

namespace logutil {

class Reader {
 public:
    // 读取一条消息
    virtual bool ReadRecord(Slice* record, std::string* scratch) = 0;
    // 上条消息的偏移
    virtual uint64_t LastRecordOffset() = 0;
    // 上条消息结束的偏移
    virtual uint64_t LastRecordEndOffset() = 0;
    virtual ~Reader()                      = 0;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_READER_H_

