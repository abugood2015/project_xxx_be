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

#include "msg_buffer.h"
#include "logutil/wal_manager.h"
#include "mq_cluster/kafka/single_kafka_client.h"

namespace msg_retry {

/**
 * 重传读取线程
 *
 * 具体的设计：
 * http://wiki.xxx.com:8080/pages/viewpage.action?pageId=1124434361
 */
class RetryReadThread : public butil::SimpleThread {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id` Kafka/Pulsar集群id
     */
    explicit RetryReadThread(int cluster_id);
    // 析构
    ~RetryReadThread();

    void Init(MsgBuffer* p_msg_buffer, logutil::WalManager* p_wal_manager);
    void SetKafkaClient(mq_cluster::SingleKafkaClient* p_kafka_client) { p_kafka_client_ = p_kafka_client; }

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop();

 private:
    // 对应的Kafka/Pulsar集群id
    const int kClusterId;
    bool b_running_;

    MsgBuffer* p_msg_buffer_;
    logutil::WalManager* p_wal_manager_;
    mq_cluster::SingleKafkaClient* p_kafka_client_;  // 用于定期刷新librdkafka内部缓存

    // WAL无可读数据项或者Buffer满时休眠的毫秒数
    static const int kSleepMs = 10;
};

}  // namespace msg_retry
