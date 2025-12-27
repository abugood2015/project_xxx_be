// Author: Larry Meng/UserLi
#pragma once

#include <butil/logging.h>
#include <brpc/server.h>

#include <memory>
#include <string>

#include "async_job.h"
#include "logutil/wal_manager.h"

namespace mq_cluster {

/**
 * Kafka/Pulsar集群的回调对象
 */
struct MqCallbackOpaque {
    /**
     * @brief 构造函数
     *
     * @param `_p_job` 异步处理结构，仅用于正常发送线程，失败重传线程为nullptr。
     * @param `_p_msg` 数据。
     */
    MqCallbackOpaque(std::shared_ptr<AsyncJob> _p_job, std::shared_ptr<xxx::logutil::WalItem> _p_item)
        : p_job(_p_job), p_item(_p_item) {}
    ~MqCallbackOpaque() {}

    // 仅在正常发送线程有效: 用于异步回复的智能指针.
    std::shared_ptr<AsyncJob> p_job;
    // 数据项.
    std::shared_ptr<xxx::logutil::WalItem> p_item;
};

}  // namespace mq_cluster
