// Author: Meng
#pragma once

#include <butil/time.h>

#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include <boost/bind.hpp>
#include <boost/function.hpp>
#include <boost/thread/thread.hpp>
#include <boost/lockfree/queue.hpp>

#include "global.h"
#include "debug_item.h"
#include "log_file.h"

namespace debug_log {

/**
 * 日志线程: 包含多个日志文件的处理.
 */
class LogThread {
 public:
    /**
     * @brief 构造函数
     *
     * @param `tid` 线程id
     */
    explicit LogThread(int tid) : tid_(tid), b_running_(true), last_handle_empty_ts_(0) {
        last_handle_empty_ts_ = butil::gettimeofday_ms();
        p_reserved_buf_       = malloc(MySingleton<global::Global>::instance().DebugEnvLogFileTruncateThreshold());
    }

 public:
    /**
     * @brief 启动线程
     */
    void Start() { t_ = make_thread(); }

    /**
     * @brief 停止线程
     */
    void Stop() {
        b_running_ = false;
        t_.interrupt();
    }

    /**
     * @brief 等待线程退出
     */
    void Join() { t_.join(); }

    /**
     * @brief 停止并等待线程退出
     */
    void StopAndJoin() {
        Stop();
        Join();
    }

 public:
    /**
     * @brief 推送单条成功解析日志到日志线程.
     * 由日志管理器调用.
     *
     * @param `uri`    xxx上报事件的标识
     * @param `name`   xxx上报事件的名称
     * @param `topic`  上报的topic名称
     * @param `app_id` 所属的app_id
     * @param `info`   单条调试信息
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int PushSuccDebug(int uri, const string &name, const string topic, int app_id, const string &info) {
        DebugItem *p_item = new DebugItem(uri, name, topic, app_id, info);
        queue_.push(p_item);
        return 0;
    }

    /**
     * @brief 推送单条失败解析日志到日志线程.
     * 由日志管理器调用.
     *
     * @param `uri`    xxx上报事件的标识
     * @param `name`   xxx上报事件的名称
     * @param `app_id` 所属的app_id
     * @param `info`   单条调试信息
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int PushFailDebug(int uri, const string &name, int app_id, const string &info) {
        DebugItem *p_item = new DebugItem(uri, name, app_id, info);
        queue_.push(p_item);
        return 0;
    }

 private:
    /**
     * @brief 创建线程
     *
     * @returns 线程对象
     */
    boost::thread make_thread() {
        boost::function0<void> f = boost::bind(&LogThread::Entry, this);
        boost::thread thrd(f);
        return thrd;
    }

    /**
     * @brief 线程的入口
     */
    void Entry();

 private:
    /**
     * @brief 处理单条日志
     *
     * @param `p_item` 单条日志信息
     */
    void HandleItem(DebugItem *p_item);

    /**
     * @brief 队列为空时的处理
     */
    void HandleEmpty();

    /**
     * @brief 刷新磁盘的处理
     */
    void HandleFlush();

    /**
     * @brief Idle文件的处理
     */
    void HandleIdle();

 private:
    int tid_;          // 线程id
    boost::thread t_;  // 线程对象
    bool b_running_;   // 运行标志

    // 队列
    boost::lockfree::queue<DebugItem *> queue_;
    // 处于open状态的日志文件字典, key是uri.
    std::map<int, std::shared_ptr<LogFile>> log_file_dict_;

    int64_t last_handle_empty_ts_;  // 最近一次处理empty的时间戳, 单位毫秒.

    // 刷新日志文件时用于保留文件当前内容的内存缓冲区
    void *p_reserved_buf_;
};

}  // namespace debug_log

