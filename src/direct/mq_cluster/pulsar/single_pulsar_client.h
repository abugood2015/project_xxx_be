// Author: Larry Meng
#pragma once

#include <xxx/singleton.h>
#include <bthread/bthread.h>
#include <butil/logging.h>
#include <pulsar/Client.h>
#include <pulsar/ClientConfiguration.h>

#include <unordered_map>
#include <string>

#include <boost/thread.hpp>

#include "brpc_pulsar_logger/brpc_logger_factory.h"
#include "double_buffering/appid_name_mapping.h"

#include "mq_cluster/mq_callback_opaque.h"
#include "mq_cluster/dynamic_speed_controller.h"
#include "server_config.pb.h"

using std::string;

namespace mq_cluster {

// 发送Pulsar返回值
enum PulsarResponeAction {
    PULSAR_ACTION_SUCCESS = 0,     // 成功
    PULSAR_ACTION_WAIT_QUOTA,      // 休眠等待, 用于没有配额的情况(发送时).
    PULSAR_ACTION_RETRY_ERROR,     // 连接错误, 网络抖动或者pulsar集群挂掉, 需要重试
    PULSAR_ACTION_NOTRETRY_ERROR,  // 各种原因失败, topic, namespace没有创建等, 不需要重试
    PULSAR_ACTION_APP_NOT_EXIST,   // 在构造完整topic时发现app_id不存在！
};

class PulsarCallback;

/**
 * 单Pulsar客户端, 单线程使用.
 */
class SinglePulsarClient {
 public:
    // 构造与析构
    explicit SinglePulsarClient(int id) : kId(id), p_client_(nullptr), p_dynamic_sp_(nullptr) {
        bthread_rwlock_init(&rw_lock_, NULL);
    }
    ~SinglePulsarClient();

    /**
     * @brief 初始化
     *
     * @param `brokers`    pulsar的服务URL
     * @param `conf`       相关的配置
     * @param `p_callback` 回调器的指针
     *
     * @returns true : 成功
     *          false: 失败
     */
    bool Init(const string &brokers, const xxx::pb3::xxxHttpBackendConf &conf, PulsarCallback *p_callback);
    // 设置动态速度控制器指针
    void SetDynamicSp(DynamicSpeedController *p_dynamic_sp) { p_dynamic_sp_ = p_dynamic_sp; }

    /**
     * @brief 向Pulsar发送消息
     *
     * @param `topic_str`  topic字符串
     * @param `app_id`     topic所属的app_id
     * @param `data`       要发送的数据起始地址
     * @param `size`       要发送的数据大小
     * @param `msg_opaque` 回调的参数
     * @param `p_b_cluster_unavailed` 发送失败时是否集群原因
     *
     * @returns 返回值的枚举
     */
    PulsarResponeAction SendEvent(const string &topic_str, uint32_t app_id, void *data, size_t size,
                                  MqCallbackOpaque *msg_opaque, bool *p_b_cluster_unavailed);

    // 程序退出时调用: 驱动内部缓存的消息发送到Pulsar.
    void Flush();

 private:
    /**
     * @brief 根据topic获取/生成Pulsar发送句柄
     *
     * @param `topic_str`      topic字符串
     * @param `app_id`         topic所属的app_id
     * @param `p_pulsar_topic` 保存生成的Pulsar的topic
     * @param `p_result`       producer创建状态码
     * @param `p_existed`      保存app_id是否存在的标识, true-存在, false-不存在.
     * @param `p_b_cluster_unavailed` 发送失败时是否集群原因
     *
     * @returns 生成的producer, nullptr表示出错.
     */
    pulsar::Producer *GetProducerFromTopic(const string &topic_str, uint32_t app_id, string *p_pulsar_topic,
                                           pulsar::Result *p_result, bool *p_existed, bool *p_b_cluster_unavailed);

    /**
     * @brief 根据topic获取Pulsar的topic
     *
     * @param `topic_str`      原topic字符串
     * @param `app_id`         topic所属的app_id
     * @param `p_pulsar_topic` 保存生成的Pulsar的topic
     * @param `p_existed`      保存app_id是否存在的标识, true-存在, false-不存在.
     *
     * @returns 生成的Pulsar的topic
     */
    string PulsarTopicFromTopic(const string &topic_str, uint32_t app_id, string *p_pulsar_topic, bool *p_existed);

    /**
     * @brief 创建Pulsar发送句柄的具体实现
     *
     * @param `topic_str`      目标topic名称
     * @param `p_result`       producer创建状态码
     *
     * @returns producer, nullptr表示出错.
     */
    pulsar::Producer *CreateProducerImpl(const string &topic_str, pulsar::Result *p_result);

    /**
     * @brief 针对单个producer字典Flush的具体实现
     *
     * @param `producer_dict` 单个producer字典
     */
    void FlushImpl(const std::unordered_map<string, pulsar::Producer *> &producer_dict);

 private:
    const int kId;

    xxx::pb3::PulsarConf conf_;      // 配置
    pulsar::Client *p_client_;        // Pulsar客户端的指针
    PulsarCallback *p_callback_obj_;  // 回调器的指针(外部传入)

    // producer字典, key是topic, value是句柄.
    std::unordered_map<string, pulsar::Producer *> producer_dict_;
    // 协程读写锁
    bthread_rwlock_t rw_lock_;
    // 需要重试的状态码
    std::unordered_set<int> retry_code_;

    // 动态速度控制器指针（仅正常发送线程用到）
    DynamicSpeedController *p_dynamic_sp_;

    // xxx马甲包app_id集合
    std::unordered_set<uint32_t> xxx_vest_;

    static const char *kPulsarTopicPrefix;  // topic前缀(Pulsar)
    static const char *kPulsarTopicSuffix;  // topic后缀(Pulsar)
};

}  // namespace mq_cluster
