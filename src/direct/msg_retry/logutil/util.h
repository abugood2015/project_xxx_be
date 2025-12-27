// Author: Larry Meng
//
// 通用工具

#ifndef xxx_LOGUTIL_UTIL_H_
#define xxx_LOGUTIL_UTIL_H_

#include <string>
#include <vector>

#include "logutil/slice.h"
#include "logutil/status.h"

namespace logutil {

class LogFile {
 public:
    LogFile(const std::string& filename, uint32_t fileno) : filename_(filename), fileno_(fileno) {}

    std::string FileName() const { return filename_; }
    uint32_t FileNo() const { return fileno_; }

    bool operator<(const LogFile& that) const { return FileNo() < that.FileNo(); }

 private:
    std::string filename_;  // 完整的文件名(不包含路径)
    uint32_t fileno_;       // 文件名包含的文件号
};
typedef std::vector<LogFile> VectorLog;

// Parse a human-readable number from "*in" into *value.  On success,
// advances "*in" past the consumed number and sets "*val" to the
// numeric value.  Otherwise, returns false and leaves *in in an
// unspecified state.
extern bool ConsumeDecimalNumber(Slice* in, uint64_t* val);

// The number encoded in the filename is stored in *number.  If the
// filename was successfully parsed, returns true.  Else return false.
// 文件名`filename`不包含路径
extern bool ParseFileName(const std::string& filename, uint64_t* number, const char* prefix);

// 在指定目录下获取以指定前缀开头的文件, 并按升序保存到p_vec.
// 注意: 得到的文件名是包含路径的!
extern Status GetSortedFile(const std::string& path, const char* prefix, VectorLog* p_vec, uint32_t* p_max_fileno);

// 日志级别
enum LogLevel {
    LOG_LEVEL_TRACE = 0,
    LOG_LEVEL_DEBUG,
    LOG_LEVEL_INFO,
    LOG_LEVEL_WARN,
    LOG_LEVEL_ERROR,
    LOG_LEVEL_FATAL,
};
/**
 * 日志回调
 *
 * `level`: 日志级别
 * `buf`: 日志内容
 */
typedef void (*LogCallback)(int level, const char* buf);

// 其中, log_cb_是日志回调的变量.
#define _log_cb_(level, buf)                  \
    {                                         \
        if (log_cb_) log_cb_((level), (buf)); \
    }
// 打印日志的宏
#define LOGUTIL_TRACE(buf) _log_cb_(LOG_LEVEL_TRACE, (buf))
#define LOGUTIL_DEBUG(buf) _log_cb_(LOG_LEVEL_DEBUG, (buf))
#define LOGUTIL_INFO(buf) _log_cb_(LOG_LEVEL_INFO, (buf))
#define LOGUTIL_WARN(buf) _log_cb_(LOG_LEVEL_WARN, (buf))
#define LOGUTIL_ERROR(buf) _log_cb_(LOG_LEVEL_ERROR, (buf))
#define LOGUTIL_FATAL(buf) _log_cb_(LOG_LEVEL_FATAL, (buf))

// 用于定位到哪个文件的哪个偏移
struct FilePtr {
    uint32_t fileno;
    uint32_t offset;
    FilePtr() : fileno(0), offset(0) {}
    FilePtr(uint32_t _fileno, int32_t _offset) : fileno(_fileno), offset(_offset) {}
};
// {fileno, offset} -> ptr
extern uint64_t ToPtr(uint32_t fileno, uint32_t offset);
extern uint64_t ToPtr(const FilePtr& fp);
// ptr -> {fileno, offset}
extern FilePtr FromPtr(uint64_t ptr);

// 生成文件名
extern std::string MakeFileName(const std::string& dir, const char* prefix, uint32_t fileno);
extern std::string MakeFileName(const std::string& dir, const char* filename);

}  // namespace logutil

#endif  // xxx_LOGUTIL_UTIL_H_

