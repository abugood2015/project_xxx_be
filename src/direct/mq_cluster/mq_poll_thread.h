// Author: Larry Meng
#pragma once

#include <butil/logging.h>
#include <butil/threading/simple_thread.h>

#include <condition_variable>  // NOLINT
#include <memory>
#include <string>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include <vector>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "mq_handler_base.h"

using std::string;

namespace mq_cluster {

/**
 * 定期调用producer的poll()函数, 以便触发消息的回调.
 */
class MqPollThread : public butil::SimpleThread {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id`          Kafka/Pulsar集群id
     * @param `p_normal_thread`     正常发送线程指针
     * @param `p_retry_send_thread` 重传发送线程指针
     * @param `p_retry_try_thread`  重传重试线程指针
     */
    MqPollThread(int cluster_id, MqHandlerBase *p_normal_thread, MqHandlerBase *p_retry_send_thread,
                 MqHandlerBase *p_retry_try_thread);
    // 析构函数
    ~MqPollThread();

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop() { b_running_ = false; }

 private:
    /**
     * @brief 具体的处理逻辑
     */
    void HandleImpl();

 private:
    // 运行的标志
    bool b_running_;
    // 本类实例对应一个Kafka/Pulsar集群
    const int kClusterId;

    // 线程的休眠时间, 单位毫秒.
    static const int kThreadIntervalMs = 50;
    // poll等待的时间间隔(单位毫秒)
    static const int kPollTimeoutMs = 5 * 1000;

    // 正常发送线程的句柄
    MqHandlerBase *p_normal_thread_;
    // 重传发送线程的句柄
    MqHandlerBase *p_retry_send_thread_;
    // 重传重试线程的句柄
    MqHandlerBase *p_retry_try_thread_;
};

}  // namespace mq_cluster
