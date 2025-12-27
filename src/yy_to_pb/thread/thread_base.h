// Author: Meng
#pragma once

#include <butil/logging.h>
#include <butil/threading/simple_thread.h>

#include <chrono>              // NOLINT
#include <thread>              // NOLINT
#include <condition_variable>  // NOLINT
#include <memory>
#include <string>

using std::string;

/**
 * 线程的基类.
 *
 * 用法：
 * 1）继承本基类
 * class XXXThread: public ThreadBase {
 *   public:
 *      // 构造函数
 *      XXXThread: ThreadBase("XXXThread") { }
 *  ...
 * };
 * 1.1）实现HandleImpl()函数.
 * 1.2）初始化interval_, 可选, 默认是1分钟.
 * 1.3）初始化delay_, 可选, 默认是1微秒.
 *
 * 2）运行线程
 * xxx::Singleton<XXXThread>::get()->Start();
 *
 * 3）停止线程
 * xxx::Singleton<XXXThread>::get()->Stop();
 */
class ThreadBase : public butil::SimpleThread {
 public:
    // 构造与析构
    explicit ThreadBase(const string &name)
        : butil::SimpleThread(name), b_running_(true), delay_(1), interval_(kDefaultInterval), name_(name) {}
    virtual ~ThreadBase() {}

    /**
     * @brief 线程运行函数
     */
    virtual void Run() final;  // NOLINT

    /**
     * @brief 停止线程运行
     */
    virtual void Stop() final;  // NOLINT

 protected:
    /**
     * @brief 具体的处理逻辑(由子类实现)
     *
     * @param `b_first` 是否第一次加载
     */
    virtual void HandleImpl(bool b_first) = 0;

 private:
    // 默认运行间隔, 单位毫秒.
    static const int kDefaultInterval = 60 * 1000;  // 1分钟

    // 条件变量, 用于可随时唤醒的休眠.
    std::condition_variable cv_;
    std::mutex cv_m_;

 protected:
    // 运行的标志
    bool b_running_;
    // 进入启动时循环回调前的延迟, 单位微秒(百万分之一秒), 默认是1微秒.
    uint64_t delay_;
    // 运行间隔, 单位毫秒, 默认为kDefaultInterval.
    int interval_;
    // 线程名称, 默认为"ThreadBase".
    string name_;
};
