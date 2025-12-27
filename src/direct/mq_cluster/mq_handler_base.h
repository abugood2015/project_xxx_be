// Author: LarryMeng/UserLi
#pragma once

#include <xxx/singleton.h>
#include <butil/logging.h>

#include <condition_variable>  // NOLINT
#include <memory>
#include <string>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include <vector>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "msg_retry/msg_buffer.h"
#include "msg_retry/set_manager.h"

#include "kafka/single_kafka_client.h"
#include "pulsar/single_pulsar_client.h"
#include "exception/exception_client.h"

#include "logutil/wal_manager.h"
#include "dynamic_speed_controller.h"
#include "server_config.pb.h"

namespace mq_cluster {

class KafkaCallback;
class PulsarCallback;

/**
 * Kafka/Pulsar集群处理器基类
 *
 * 子类如下：
 * 正常发送线程，即MqCluster类。
 * 重传发送线程。
 * 重传重试线程。
 * 回调处理的基类，即MqCallbackBase。
 */
class MqHandlerBase {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id` Kafka/Pulsar集群id
     * @param `b_normal`   true: 正常发送线程; false: 重传线程.
     * @param `b_send`     true: 重传发送线程; false: 重传重试线程.
     * @param `b_pulsar`   true: Pulsar集群; false: Kafka集群.
     */
    MqHandlerBase(int cluster_id, bool b_normal, bool b_send, bool b_pulsar);
    // 析构
    ~MqHandlerBase();

    /**
     * @brief 初始化
     *
     * @param `brokers`           集群
     * @param `cfg`               配置对象
     * @param `p_wal_manager`     WAL失败文件管理器指针
     * @param `p_buffer`          数据项Buf指针
     * @param `p_set_manager`     待处理集合指针
     * @param `p_dynamic_sp`      动态速度控制器指针
     * @param `p_kafka_callback`  Kafka回调对象指针
     * @param `p_pulsar_callback` Pulsar回调对象指针
     *
     * @returns 成功与否
     */
    bool InitHandlerBase(const string &brokers, const xxx::pb3::xxxHttpBackendConf &cfg,
                         logutil::WalManager *p_wal_manager, msg_retry::MsgBuffer *p_buffer,
                         msg_retry::SetManager *p_set_manager, DynamicSpeedController *p_dynamic_sp);

    /**
     * @brief 回调处理的初始化
     *
     * @param `p_wal_manager` WAL失败文件管理器指针
     * @param `p_buffer`      数据项Buf指针
     * @param `p_set_manager` 待处理集合指针
     * @param `p_dynamic_sp`  动态速度控制器指针
     */
    void InitCallbackBase(logutil::WalManager *p_wal_manager, msg_retry::MsgBuffer *p_buffer,
                          msg_retry::SetManager *p_set_manager, DynamicSpeedController *p_dynamic_sp);

    /**
     * @brief 刷新librdkafka-producer句柄内部缓存队列，使得消息回调函数被触发。
     * 由线程(当前是MqPollThread)定期调用.
     *
     * @param `timeout_ms` specifies the maximum amount of time (in milliseconds).
     */
    void Poll(int timeout_ms = 1000) {
        if (!bPulsar) {
            kafka_client_.Poll(timeout_ms);
        }
    }

    /**
     * @brief 是否需要等待集群的回调才回复上游
     *
     * @returns true: 需要等待。
     *         false: 不需要。
     */
    bool NeedWaitingCallback() { return b_need_waiting_callback_; }

    // /**
    //  * @brief 获取集群id
    //  *
    //  * @returns 集群id
    //  */
    // int ClusterId() { return kClusterId; }

    // /**
    //  * @brief 获取集群broker
    //  *
    //  * @returns 集群broker地址
    //  */
    // string Brokers() { return brokers_; }

 protected:
    /**
     * @brief 子类具体的初始化
     */
    virtual void InitImpl() {}

    /**
     * @brief 正常发送线程往Kafka发送消息
     *
     * @param `p_job`  异步回复的结构体智能指针
     * @param `p_item` 目标消息
     */
    void NormalThreadSendToKafka(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item) {
        if (p_dynamic_sp_->ClusterAvailable()) {
            SendToKafkaImpl(p_job, p_item);
        } else {  // 如果集群不可用，直接存盘。
            bool b_succed = SaveToDisk(p_item);
            // 异步回复
            ResponseAsync(p_job, b_succed);
        }
    }

    /**
     * @brief 正常发送线程往Pulsar发送消息
     *
     * @param `p_job`  异步回复的结构体智能指针
     * @param `p_item` 目标消息
     */
    void NormalThreadSendToPulsar(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item) {
        if (p_dynamic_sp_->ClusterAvailable()) {
            SendToPulsarImpl(p_job, p_item);
        } else {  // 如果集群不可用，直接存盘。
            bool b_succed = SaveToDisk(p_item);
            // 异步回复
            ResponseAsync(p_job, b_succed);
        }
    }

    /**
     * @brief 失败重传线程往Kafka发送消息
     *
     * @param `p_item` 目标消息
     */
    void RetryThreadSendToKafka(std::shared_ptr<xxx::logutil::WalItem> p_item) { SendToKafkaImpl(nullptr, p_item); }

    /**
     * @brief 失败重传线程往Pulsar发送消息
     *
     * @param `p_item` 目标消息
     */
    void RetryThreadSendToPulsar(std::shared_ptr<xxx::logutil::WalItem> p_item) { SendToPulsarImpl(nullptr, p_item); }

    /**
     * @brief 驱动内部缓存的消息发送到kafka/pulsar.
     */
    void Flush() {
        if (!bPulsar) {
            kafka_client_.Flush();
        } else {
            pulsar_client_.Flush();
        }
    }

    /**
     * @brief 消息存盘
     *
     * @param `p_item` 目标消息
     *
     * @returns 成功与否
     */
    bool SaveToDisk(std::shared_ptr<xxx::logutil::WalItem> p_item);

    /**
     * @brief 异步回复客户端
     *
     * @param `p_job`    异步回复的结构体智能指针
     * @param `b_succed` 是否成功处理
     */
    void ResponseAsync(std::shared_ptr<AsyncJob> p_job, bool b_succed) {
        // 需要等待本集群回调 且 本次是(多消息+多集群)最后一次回调
        if (NeedWaitingCallback() && p_job->Callback(b_succed)) {
            // 统一回复
            AsyncJob::SetAsyncResp(p_job);
        }
    }

    /**
     * @brief 获取Kafka客户端
     *
     * @returns 指针
     */
    SingleKafkaClient *KafkaClient() { return &kafka_client_; }

 private:
    /**
     * @brief 往Kafka发送消息的具体实现
     *
     * @param `p_job`  异步回复的结构体智能指针，只用于正常发送线程，失败重传线程传入nullptr。
     * @param `p_item` 目标消息
     */
    void SendToKafkaImpl(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item);

    /**
     * @brief 往Pulsar发送消息的具体实现
     *
     * @param `p_job`  异步回复的结构体智能指针，只用于正常发送线程，失败重传线程传入nullptr。
     * @param `p_item` 目标消息
     */
    void SendToPulsarImpl(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item);

    /**
     * @brief 消息需要重试时的处理, 包括正常发送线程和重传线程的处理.
     *
     * @param `p_job`  异步回复的结构体智能指针，只用于正常发送线程，失败重传线程传入nullptr。
     * @param `p_item` 目标消息
     */
    void RetryProcess(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item);

    /**
     * @brief 消息不需要重试时的处理, 包括正常发送线程和重传线程的处理.
     *
     * @param `p_job`  异步回复的结构体智能指针，只用于正常发送线程，失败重传线程传入nullptr。
     * @param `p_item` 目标消息
     * @param `reason` 异常原因
     */
    void DoNotRetryProcess(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item,
                           std::string reason);

    /**
     * @brief 检查是否还有发送配额
     *
     * @returns 成功与否
     */
    bool IsWithinQuota() {
        // 留作以后扩展
        return true;
    }

 protected:
    // 运行的标志
    bool b_running_;
    // 本类实例对应一个Kafka/Pulsar集群
    const int kClusterId;
    // 区分 正常发送线程 与 重传线程
    const bool bNormalCall;
    // 区分 重传发送 与 重传重试 线程。
    const bool bRetrySend;
    // 是否Pulsar集群
    const bool bPulsar;

    // 集群broker地址
    string brokers_;
    // 配置对象
    xxx::pb3::DirectConf conf_;
    // 当前集群在回复上游时是否无需等待kafka/pulsar集群的回调
    bool b_need_waiting_callback_;  // 默认是true，除非在配置文件指定才能不必等待。

    // WAL失败文件管理器指针
    logutil::WalManager *p_wal_manager_;
    // 数据项Buf指针
    msg_retry::MsgBuffer *p_msg_buffer_;
    // 待处理集合指针
    msg_retry::SetManager *p_set_manager_;
    // 动态速度控制器指针
    DynamicSpeedController *p_dynamic_sp_;

    // Kafka客户端
    SingleKafkaClient kafka_client_;
    // Pulsar客户端
    SinglePulsarClient pulsar_client_;
    // 回调对象指针
    KafkaCallback *p_kafka_callback_;
    PulsarCallback *p_pulsar_callback_;

    // 没有发送配额时休眠的毫秒数
    static const int kSleepMsWhenQuotaEmpey = 10;
};

}  // namespace mq_cluster
