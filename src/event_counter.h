// Author: LarryMeng, User.
#pragma once

#include <pthread.h>
#include <bvar_request_recorder.h>
#include <xxx/singleton.h>
#include <bthread/bthread.h>
#include <butil/time.h>
#include <butil/logging.h>
#include <google/protobuf/util/json_util.h>

#include <atomic>
#include <fstream>
#include <map>
#include <unordered_map>
#include <string>
#include <vector>
#include <utility>

#include <boost/thread.hpp>

#include "tools/utils.h"
#include "kafka_client.h"
#include "event_config_manager.h"
#include "bvar_event_recorder.h"

#include "http.pb.h"

using std::map;
using std::string;
using std::unordered_map;

class EventMetric {
 public:
    EventMetric() : m_recorder(nullptr) {}
    EventMetric(const string &name, bool issub);
    EventMetric(const string &name, int count);

    /**
     * @brief 初始化 FE机房号统计用到recorder(每个fe_group_id对应一个recorder), 避免expose()时同名.
     *
     * @param `fe_group_id` FE机房号
     * @param `app_id`      为了区分不同的项目
     */
    void InitFeMetric(uint32_t fe_group_id, uint32_t app_id) {
        char sz_expose_name[1024];
        snprintf(sz_expose_name, sizeof(sz_expose_name), "FE_METRIC:%u_%u", fe_group_id, app_id);
        m_recorder = new BvarEventRecorder(sz_expose_name);
    }

    /**
     * @brief 初始化 App流量统计用到recorder(每个app_id对应一个recorder), 避免expose()时同名.
     *
     * @param `group_id` 机房号
     * @param `app_id`  为了区分不同的项目
     */
    void InitAppTrafficMetric(uint32_t group_id, uint32_t app_id) {
        char sz_expose_name[1024];
        snprintf(sz_expose_name, sizeof(sz_expose_name), "APP_TRAFFIC_METRIC:%u_%u", group_id, app_id);
        m_recorder = new BvarEventRecorder(sz_expose_name);
    }

    /**
     * @brief 初始化 Topic多写集群缺失用到recorder(每个topic对应一个recorder), 避免expose()时同名.
     *
     * @param `topic` 机房号
     */
    void InitTopicClusterLossMetric(const string &topic) {
        char sz_expose_name[1024];
        snprintf(sz_expose_name, sizeof(sz_expose_name), "TOPIC_CLUSTER_LOSS_METRIC:%s", topic.c_str());
        m_recorder = new BvarEventRecorder(sz_expose_name);
    }

    ~EventMetric();

 public:
    void addEventMetric(const unsigned int size) {
        m_recorder->addnum();
        m_recorder->addsize(size);
    }
    uint32_t getMetricNumLastMin() const { return m_recorder->getnumlastmin(); }
    uint64_t getMetricSizeLastMin() const { return m_recorder->getsizelastmin(); }

 public:
    string m_name;
    bool m_issub;

 private:
    BvarEventRecorder *m_recorder;
};

class EventCounter {
 public:
    EventCounter();
    virtual ~EventCounter();
    void Init(const string &server_name, bool is_http, KafkaClient *kafkaClient, bool send_kafka, bool is_test,
              const string &localip);

 private:
    void addEventMetric(const std::string &name, const unsigned int size, bool issub);
    void extractSendList(std::vector<std::string> &sendKafkaList);  // NOLINT
    // 统计region信息
    void addRegionEventMetric(const std::string &name, const unsigned int size, bool issub,
                              const std::string &app_name);
    void extractRegionSendList(std::vector<std::string> &sendKafkaList);  // NOLINT

    // 统计xxx系统当前QPS、CPU、Memory信息
    // 统计系统负载信息
    float process_load_average();
    // 统计进程内存信息
    float process_mem_usage();
    // 统计进程CPU占用率信息
    float process_cpu_usage();
    int64_t get_cpu_total_occupy();
    int64_t get_cpu_proc_occupy();
    void extractSystemSendList(std::vector<std::string> &sendKafkaList);  // NOLINT
    // 根据枚举类型判断要发往哪个Topic
    enum TYPE { SEND_EVENT, SEND_REGION, SEND_SYSTEM, FE_METRIC, APP_TRAFFIC_METRIC, TOPIC_CLUSTER_LOSS_METRIC };
    void sendKafka(std::vector<std::string> &sendList, TYPE type);  // NOLINT

 public:
    void addGeneralEventMetric(const std::string &topic, const unsigned int size);
    void addCommonEventMetric(const std::string &topic, const unsigned int size, const ResultCache &rCache);
    // 统计region事件信息
    void addRegionEventMetric(const std::string &region, const unsigned int size, const std::string &app_name);
    void sendEventMetric();
    void sendEventRegionMetric();

    /**
     * @brief 增加一条fe统计信息
     *
     * @param `fe_group_id` FE机房号
     * @param `app_id`      区分不同的app
     * @param `size`        上报的大小(单位字节)
     */
    void AddFeMetrics(uint32_t fe_group_id, uint32_t app_id, uint32_t size);

    /**
     * @brief 增加一条App流量统计数据
     *
     * @param `group_id`    机房号
     * @param `app_id`      区分不同的app
     * @param `size`        上报的大小(单位字节)
     */
    void AddAppTrafficMetrics(uint32_t group_id, uint32_t app_id, uint32_t size);

    /**
     * @brief 增加一条Topic多写集群缺失的统计数据
     *
     * @param `topic`       目标topic
     * @param `size`        上报的大小(单位字节)
     */
    void AddTopicMultiClusterLossMetrics(const string &topic, uint32_t size);

    /**
     * @brief 将fe统计信息发送到kafka
     */
    void SendFeMetricsToKafka();

    /**
     * @brief 将App流量统计信息发送到kafka
     */
    void SendAppTrafficMetricsToKafka();

    /**
     * @brief 将Topic多写集群缺失统计信息发送到kafka
     */
    void SendTopicMultiClusterLossMetricsToKafka();

    // 发送xxx系统当前QPS、CPU、Memory信息
    void sendSystemMetric();

 private:
    std::map<std::string, EventMetric *> *event_metrics;
    std::map<std::string, std::map<std::string, EventMetric *>> *region_event_metrics;

    // FE机房的统计信息.
    // key1: fe_group_id
    // key2: app_id
    map<uint32_t, map<uint32_t, EventMetric>> fe_metrics_;

    // App流量统计.
    // key1: group_id
    // key2: app_id
    map<uint32_t, map<uint32_t, EventMetric>> app_traffic_metrics_;

    // Topic多写集群缺失的统计
    // key: topic
    map<string, EventMetric> topic_cluster_loss_metrics_;
    pthread_rwlock_t topic_cluster_loss_rwlock_;

    pthread_rwlock_t m_rwlock;
    pthread_rwlock_t m_region_rwlock;
    pthread_rwlock_t fe_rwlock_;
    pthread_rwlock_t app_traffic_rwlock_;

    int m_is_http;
    KafkaClient *m_kafkaClient;
    bool m_is_send_kafka;
    bool m_is_test;
    string m_localip;
    __pid_t m_pid;

    // 保存上一次上报统计的total_cpu_time和proc_cpu_time
    int64_t total_cpu_time_prev;
    int64_t proc_cpu_time_prev;

    // 原子计数count用于region对应的app_name统计
    atomic_int count;

    // 发送到xxx系统信息的server_name
    std::string m_server_name;
};
