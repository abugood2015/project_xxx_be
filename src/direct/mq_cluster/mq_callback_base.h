// Author: Larry Meng/UserLi
#pragma once

#include <butil/logging.h>
#include <brpc/server.h>

#include <memory>
#include <string>

#include "async_job.h"
#include "mq_handler_base.h"
#include "mq_callback_opaque.h"

namespace mq_cluster {

/**
 * Kafka/Pulsar集群的消息回调器基类
 *
 * 子类包括：
 * KafkaCallback
 * PulsarCallback
 */
class MqCallbackBase : public MqHandlerBase {
 public:
    // 继承构造
    using MqHandlerBase::MqHandlerBase;
    // 析构
    virtual ~MqCallbackBase() {}

 protected:
    /**
     * @brief 成功回调处理
     *
     * @param `p_job`      异步回复的结构体智能指针
     * @param `p_callback` 回调对象的指针
     */
    void SuccCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback);

    /**
     * @brief 失败回调处理
     *
     * @param `p_job`      异步回复的结构体智能指针
     * @param `p_callback` 回调对象的指针
     * @param `reason`     失败原因
     */
    void FailedCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback, const string &reason);

 private:
    /**
     * @brief 正常发送线程的成功回调处理
     *
     * @param `p_job` 异步回复的结构体智能指针
     */
    void NormalThreadSuccCallBack(std::shared_ptr<AsyncJob> p_job);

    /**
     * @brief 正常发送线程的失败回调处理
     *
     * @param `p_job`      异步回复的结构体智能指针
     * @param `p_callback` 回调对象的指针
     */
    void NormalThreadFailedCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback);

    /**
     * @brief 失败重传线程的成功回调处理
     *
     * @param `p_callback` 回调对象的指针
     */
    void RetryThreadSuccCallBack(MqCallbackOpaque *p_callback);

    /**
     * @brief 失败重传线程的失败回掉处理
     *
     * @param `p_callback` 回掉对象的指针
     */
    void RetryThreadFailedCallBack(MqCallbackOpaque *p_callback);
};

}  // namespace mq_cluster
