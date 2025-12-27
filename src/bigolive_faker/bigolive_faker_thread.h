// Author: Meng
#pragma once

#include <butil/logging.h>

#include <vector>

#include <iostream>
#include <boost/bind.hpp>
#include <boost/function.hpp>
#include <boost/thread/thread.hpp>

#include "global.h"
#include "db/mysql_helper.h"
#include "tools/my_singleton.h"
#include "xxxlive_faker_monitor.h"
#include "double_buffering/xxxlive_fake_user_dbuf.h"

namespace xxxlive_faker {

/**
 * xxxLive虚假用户单例线程.
 *
 * 用法：
 * 1）启动
 * 2）停止
 * 3）等待退出
 */
class xxxLiveFakerThread {
 public:
    /**
     * @brief 默认构造函数
     */
    xxxLiveFakerThread() : b_running_(true), last_modify_(0), b_exceeded_(false) {
        //
    }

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

 private:
    /**
     * @brief 线程的入口
     */
    void Entry();

    /**
     * @brief 具体的处理
     *
     * @param `b_first` 是否首次处理
     */
    void Handle(bool b_first);

    /**
     * @brief 创建线程
     *
     * @returns 线程对象
     */
    boost::thread make_thread() {
        boost::function0<void> f = boost::bind(&xxxLiveFakerThread::Entry, this);
        boost::thread thrd(f);
        return thrd;
    }

 private:
    boost::thread t_;  // 线程对象
    bool b_running_;
    bool b_exceeded_;  // 加载的量是否超过阈值

    time_t last_modify_;  // 数据表的上次修改时间
    MySQLHelper mysql_;
};

}  // namespace xxxlive_faker
