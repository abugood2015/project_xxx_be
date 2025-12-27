// Author: Meng
#pragma once

#include <xxx/singleton.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <butil/logging.h>
#include <fmt/core.h>

#include <algorithm>
#include <string>
#include <vector>

#include "global.h"
#include "debug_item.h"
#include "tools/my_singleton.h"
#include "tools/utility.h"
#include "double_buffering/appid_name_mapping.h"

using std::string;
using std::vector;

namespace debug_log {

/**
 * 日志文件: 操作单个日志文件.
 *
 * 为了使得日志文件开头显示最新的调试信息, 设计了两层缓存：
 * 1）日志信息先是保存到vector, 如果vector满了再写入到磁盘.
 *
 * 2）将vector数据写入磁盘:
 * 为了避免频繁刷盘, 使用了临时缓冲区.
 * vector的数据先是追加到临时缓冲区, 临时缓冲区满了再落盘.
 * 最后再将临时缓冲区落盘.
 */
class LogFile {
 public:
    /**
     * @brief 构造函数
     *
     * @param `uri`        对应的xxx上报事件uri
     * @param `app_id`     对应的app名称
     * @param `event_name` 对应的事件名称
     * @param `p_buf`      缓冲区
     */
    LogFile(int uri, int app_id, const string& event_name, void* p_buf)
        : uri_(uri)
        , app_id_(app_id)
        , event_name_(event_name)
        , fd_(-1)
        , last_flush_ts_(0)
        , last_write_ts_(0)
        , buffer_size_(0)
        , tmp_pos_(0)
        , p_reserved_buf_(p_buf) {
        full_filename_ =
            fmt::format("{}/{}.log", MySingleton<global::Global>::instance().DebugEnv().log_file_path(), uri);
        Open();
        buffer_.reserve(kWritableFileBufferLine);
    }

    ~LogFile() { Close(); }

 public:
    /**
     * @brief 关闭文件
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int Close();

    /**
     * @brief 写入数据
     *
     * @param `p_item` 数据项
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int Write(DebugItem* p_item);

    /**
     * @brief 将应用层缓存的数据刷新到磁盘
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int Flush();

    /**
     * @brief 截断文件: 删除文件内老数据，保留新数据。
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int Truncate();

    /**
     * @brief 获取当前文件的大小
     *
     * @returns size
     */
    uint64_t FileSize() {
        struct ::stat file_stat;
        ::stat(full_filename_.c_str(), &file_stat);
        return file_stat.st_size;
    }

    /**
     * @brief 上次刷新磁盘的时间戳, 单位毫秒.
     *
     * @returns ts
     */
    int64_t LastFlushTs() { return last_flush_ts_; }

    /**
     * @brief 上次日志写入的时间戳, 单位毫秒.
     *
     * @returns ts
     */
    int64_t LastWriteTs() { return last_write_ts_; }

 private:
    /**
     * @brief 打开文件
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int Open();

    /**
     * @brief 将数据写入临时缓冲区
     *
     * @param `data` 数据
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int WriteToBuffer(const string& data);

    /**
     * @brief 将临时缓冲区的内容刷入磁盘
     */
    void FlushBuffer();

    /**
     * @brief 将数据写入文件
     *
     * @param `data` 数据缓冲区的起始地址
     * @param `size` 数据的大小
     *
     * @returns 0: 成功.
     *         -1: 失败.
     */
    int WriteUnbuffered(const char* data, size_t size);

 private:
    int uri_;  // 对应的xxx上报事件的标识
    int app_id_;
    string event_name_;
    string full_filename_;  // 包含路径的完整文件名
    int fd_;                // 文件句柄

    // 日志文件固定的开头字符串
    string fixed_header_;

    int64_t last_flush_ts_;  // 上次刷新磁盘的时间戳, 单位毫秒.
    int64_t last_write_ts_;  // 上次写入的时间戳, 单位毫秒.

    // 应用层缓存的大小: 64KB.
    static const size_t kWritableFileBufferSize = 65536;
    // 应用层缓存的容量: 100行.
    static const int kWritableFileBufferLine = 100;
    // 缓存的数据项
    struct CacheItem {
        int64_t ts;         // 时间戳, 单位秒.
        DebugItem* p_item;  // 单条调试信息

        explicit CacheItem(DebugItem* _p_item) : ts(butil::gettimeofday_s()), p_item(_p_item) {}
    };
    // 应用层缓存的载体
    vector<CacheItem> buffer_;
    // 应用层缓存当前大小
    size_t buffer_size_;

    // 临时缓冲区, 避免频繁刷盘.
    char tmp_buf_[kWritableFileBufferSize];
    size_t tmp_pos_;

    // 刷新日志文件时用于保留文件当前内容的内存缓冲区
    // 日志线程传入
    void* p_reserved_buf_;

 private:
    /**
     * @brief 格式化日志格式
     *
     * @param `iter` 迭代器
     *
     * @returns 格式后的单条日志
     */
    string FormatLog(const vector<CacheItem>::reverse_iterator& iter);
};

}  // namespace debug_log

