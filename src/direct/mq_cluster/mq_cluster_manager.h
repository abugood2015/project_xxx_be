// Author: Larry Meng/UserLi(UserLi@xxx.com)
#pragma once

#include <fmt/core.h>

#include <memory>
#include <set>
#include <string>
#include <vector>
#include <unordered_map>

#include "async_job.h"
#include "mq_cluster.h"
#include "cubefs_assistant_thread.h"

#include "exception/exception_client.h"
#include "event_counter.h"
#include "tools/my_singleton.h"
#include "wechat_robot/robot.h"
#include "global.h"
#include "server_config.pb.h"

using std::string;

namespace mq_cluster {

/**
 * 消息队列集群的全局管理器(单例)
 */
class MQClusterManager {
 public:
    // 构造与析构
    MQClusterManager();
    ~MQClusterManager();

    /**
     * @brief 初始化
     *
     * @param `cfg` 配置对象
     * @param `p_event_counter` 统计器
     *
     * @returns 成功与否
     */
    bool Init(const xxx::pb3::xxxHttpBackendConf &cfg, EventCounter *p_event_counter);

    /**
     * @brief 启动各个Kafka/Pulsar集群内部处理线程
     */
    void Start();

    /**
     * @brief 停止各个Kafka/Pulsar集群内部处理线程
     */
    void Stop();

    /**
     * @brief 发送到集群
     * 由brpc处理逻辑调用.
     *
     * @param `p_job` 异步回复的结构体智能指针
     */
    void Send(std::shared_ptr<AsyncJob> p_job);

 private:
    /**
     * @brief 初始化集群字典
     *
     * @param `cfg` 配置对象
     *
     * @returns 成功与否
     */
    bool InitClusterDict(const xxx::pb3::xxxHttpBackendConf &cfg);

    /**
     * @brief 判断集群是否存在
     *
     * @param `cluster_id` 要判断的集群id
     *
     * @returns true: 存在
     *         false: 不存在
     */
    bool JudgeClusterExist(int cluster_id) {
        if (cluster_dict_.end() != cluster_dict_.find(cluster_id)) {
            return true;
        }
        return false;
    }

 private:
    // 消息队列集群的字典
    // key: 集群id.
    std::unordered_map<int, std::shared_ptr<MqCluster>> cluster_dict_;
    // 副集群的字典
    // key: 集群id.
    // value: MqCluster指针，初始化为nullptr。
    std::unordered_map<int, std::shared_ptr<MqCluster>> slave_cluster_dict_;
    // cubefs辅助线程
    CubefsAssistantThread cubefs_asst_thread_;

    // 默认Kafka集群ID固定为0
    static const int kDefaultKafkaClusterId;
    // 默认Pulsar集群ID固定为1
    static const int kDefaultPulsarClusterId;
    // 单条消息最大长度：5MB
    static const size_t kSingleMsgMaxSize = 5 * 1024 * 1024;

    // 是否需要按照appid选择集群发送
    bool b_send_cluster_by_app_id_;
    // Metrics统计器指针(外部传入)
    EventCounter *p_event_counter_;
};

}  // namespace mq_cluster
