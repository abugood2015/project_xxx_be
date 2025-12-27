// Author: LarryMeng/UserLi
#pragma once

#include <butil/logging.h>
#include <butil/threading/simple_thread.h>

#include <memory>
#include <string>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include <vector>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "mq_cluster/mq_handler_base.h"

namespace msg_retry {

/**
 * 重传发送线程
 *
 * 具体的设计：
 * http://wiki.xxx.com:8080/pages/viewpage.action?pageId=1124434361
 */
class RetrySendThread : public mq_cluster::MqHandlerBase, public butil::SimpleThread {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id` Kafka/Pulsar集群id
     * @param `b_pulsar`   true: Pulsar集群; false: Kafka集群.
     */
    RetrySendThread(int cluster_id, bool b_pulsar);
    // 析构
    ~RetrySendThread();

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop();

 protected:
    /**
     * @brief 子类具体的初始化
     */
    virtual void InitImpl() {
        if (0 != conf_.pending_set_capacity()) {
            const_cast<uint32_t &>(kPendingSetCapacity) = conf_.pending_set_capacity();
        }
    }

 private:
    // Buffer无可读数据项或者待处理集合满时休眠的毫秒数
    static const int kSleepMs = 10;
    // 待处理集合默认容量
    static const uint32_t kDefaultPendingSetCapacity = 30000;
    // 待处理集合的容量
    const uint32_t kPendingSetCapacity;
};

}  // namespace msg_retry
