// Author: LarryMeng, User.

#include "event_counter.h"

#define EVENT_COUNTER_TOPIC "event_statistic"
#define EVENT_REGION_COUNTER_TOPIC "event_region_statistic"
#define SYSTEM_REPORT_TOPIC "system_report_statistic"
// FE统计的topic名称
#define FE_METRIC_TOPIC "xxx_fe_statistic"
// App流量统计的topic名称
#define APP_TRAFFIC_METRIC_TOPIC "likee-xxx-app_traffic_statistic"
// Topic多写集群缺失统计的topic名称
#define TOPIC_CLUSTER_LOSS_METRIC_TOPIC "likee-xxx-topic_cluster_loss_statistic"

EventMetric::EventMetric(const string &name, bool issub) : m_name(name), m_issub(issub) {
    m_recorder = new BvarEventRecorder(name);
}

EventMetric::EventMetric(const string &name, int count) : m_name(name), m_issub(false) {
    std::string sub_string = std::to_string(count);
    m_recorder             = new BvarEventRecorder(name + "_" + sub_string);
}

EventMetric::~EventMetric() { delete m_recorder; }
////////////////////////////////////////////////////////////////////////////////
EventCounter::EventCounter()
    : event_metrics(NULL)
    , m_is_http(0)
    , m_kafkaClient(NULL)
    , m_is_send_kafka(false)
    , m_is_test(false)
    , m_pid(0)
    , total_cpu_time_prev(0)
    , proc_cpu_time_prev(0)
    , count(0) {
    pthread_rwlock_init(&m_rwlock, NULL);
    pthread_rwlock_init(&m_region_rwlock, NULL);
    pthread_rwlock_init(&fe_rwlock_, NULL);
    pthread_rwlock_init(&app_traffic_rwlock_, NULL);
    pthread_rwlock_init(&topic_cluster_loss_rwlock_, NULL);
}

EventCounter::~EventCounter() {
    if (event_metrics) {
        std::map<std::string, EventMetric *>::iterator itor = event_metrics->begin();
        for (; itor != event_metrics->end(); itor++) {
            EventMetric *metric = itor->second;
            delete metric;
        }
        delete event_metrics;
    }
    if (region_event_metrics) {
        std::map<std::string, std::map<std::string, EventMetric *>>::iterator ritor = region_event_metrics->begin();
        for (; ritor != region_event_metrics->end(); ritor++) {
            std::map<std::string, EventMetric *>::iterator rritor = ritor->second.begin();
            for (; rritor != ritor->second.end(); rritor++) {
                EventMetric *metric = rritor->second;
                delete metric;
            }
        }
        delete region_event_metrics;
    }
    pthread_rwlock_destroy(&m_rwlock);
    pthread_rwlock_destroy(&m_region_rwlock);
    pthread_rwlock_destroy(&fe_rwlock_);
    pthread_rwlock_destroy(&app_traffic_rwlock_);
}

void EventCounter::Init(const string &server_name, bool is_http, KafkaClient *kafkaClient, bool send_kafka,
                        bool is_test, const string &localip) {
    m_is_http            = is_http ? 1 : 0;
    m_kafkaClient        = kafkaClient;
    event_metrics        = new std::map<std::string, EventMetric *>();
    region_event_metrics = new std::map<std::string, std::map<std::string, EventMetric *>>();
    m_is_send_kafka      = send_kafka;
    m_is_test            = is_test;
    m_localip            = localip;
    m_pid                = getpid();
    m_server_name        = server_name;
}

void EventCounter::extractSendList(std::vector<std::string> &sendKafkaList) {
    pthread_rwlock_rdlock(&m_rwlock);
    time_t currentTime                                  = time(NULL);
    int64_t timestamp                                   = static_cast<int64_t>(currentTime) * 1000;
    std::map<std::string, EventMetric *>::iterator itor = event_metrics->begin();
    int ignore                                          = 0;
    for (; itor != event_metrics->end(); itor++) {
        EventMetric *metric = itor->second;
        stringstream strKafkaMetric;
        int count = metric->getMetricNumLastMin();
        if (count == 0) {
            ignore++;
            continue;
        }
        uint64_t size = metric->getMetricSizeLastMin();
        strKafkaMetric << "{\"ip\":\"" << m_localip << "\",\"topic\":\"" << metric->m_name << "\",\"count\":" << count
                       << ",\"size\":" << size << ",\"rtime\":" << currentTime << ",\"ishttp\":" << m_is_http
                       << ",\"issub\":" << (metric->m_issub ? "1" : "0") << ",\"pid\":" << m_pid
                       << ",\"timestamp\":" << timestamp << "}";
        sendKafkaList.push_back(strKafkaMetric.str());
    }
    LOG(INFO) << "extractSendList metric_size:" << event_metrics->size() << ", send_size:" << sendKafkaList.size()
              << ", ignore_size:" << ignore;
    pthread_rwlock_unlock(&m_rwlock);
}

void EventCounter::extractRegionSendList(std::vector<std::string> &sendKafkaList) {
    pthread_rwlock_rdlock(&m_region_rwlock);
    time_t currentTime = time(NULL);
    int64_t timestamp  = static_cast<int64_t>(currentTime) * 1000;
    std::map<std::string, std::map<std::string, EventMetric *>>::iterator itor = region_event_metrics->begin();
    int ignore                                                                 = 0;
    for (; itor != region_event_metrics->end(); itor++) {
        std::map<std::string, EventMetric *>::iterator itors = itor->second.begin();
        for (; itors != itor->second.end(); itors++) {
            EventMetric *metric = itors->second;
            stringstream strKafkaMetric;
            int count = metric->getMetricNumLastMin();
            if (count == 0) {
                ignore++;
                continue;
            }
            uint64_t size = metric->getMetricSizeLastMin();
            strKafkaMetric << "{\"ip\":\"" << m_localip << "\",\"region\":\"" << itor->first << "\",\"app_name\":\""
                           << metric->m_name << "\",\"count\":" << count << ",\"size\":" << size
                           << ",\"rtime\":" << currentTime << ",\"ishttp\":" << m_is_http
                           << ",\"issub\":" << (metric->m_issub ? "1" : "0") << ",\"pid\":" << m_pid
                           << ",\"timestamp\":" << timestamp << "}";
            sendKafkaList.push_back(strKafkaMetric.str());
        }
    }
    LOG(INFO) << "extractRegionSendList metric_size:" << region_event_metrics->size()
              << ", send_size:" << sendKafkaList.size() << ", ignore_size:" << ignore;
    pthread_rwlock_unlock(&m_region_rwlock);
}

void EventCounter::extractSystemSendList(std::vector<std::string> &sendKafkaList) {
    int64_t timestamp = static_cast<int64_t>(time(NULL)) * 1000;
    stringstream strKafkaMetric;
    int qps = (xxx::Singleton<BvarRequestRecorder>::get()->GetRequestSuccLastMin() +
               ::xxx::Singleton<BvarRequestRecorder>::get()->GetRequestFailLastMin()) /
              60;
    float cpu_usage    = process_cpu_usage();
    float memory_usage = process_mem_usage();
    float load_average = process_load_average();
    strKafkaMetric << "{\"server_name\":\"" << m_server_name << "\",\"ip\":\"" << m_localip << "\",\"qps\":" << qps
                   << ",\"cpu_usage\":" << cpu_usage << ",\"load_average\":" << load_average
                   << ",\"memory_usage\":" << memory_usage << ",\"timestamp\":" << timestamp << "}";

    sendKafkaList.push_back(strKafkaMetric.str());
    LOG(INFO) << "qps:" << qps << ", cpu_usage:" << cpu_usage << ", load_average:" << load_average
              << ", memory_usage:" << memory_usage;
}

void EventCounter::addEventMetric(const std::string &name, const unsigned int size, bool issub) {
    pthread_rwlock_rdlock(&m_rwlock);
    std::map<std::string, EventMetric *>::iterator itor = event_metrics->find(name);
    if (itor != event_metrics->end()) {
        itor->second->addEventMetric(size);
        pthread_rwlock_unlock(&m_rwlock);
        return;
    }
    pthread_rwlock_unlock(&m_rwlock);

    pthread_rwlock_wrlock(&m_rwlock);
    std::map<std::string, EventMetric *>::iterator recheck_itor = event_metrics->find(name);
    if (recheck_itor != event_metrics->end()) {
        recheck_itor->second->addEventMetric(size);
        pthread_rwlock_unlock(&m_rwlock);
        return;
    }

    EventMetric *evn_metric = new EventMetric(name, issub);
    event_metrics->insert(make_pair(name, evn_metric));
    evn_metric->addEventMetric(size);
    pthread_rwlock_unlock(&m_rwlock);
    return;
}

void EventCounter::addRegionEventMetric(const std::string &name, const unsigned int size, bool issub,
                                        const std::string &app_name) {
    pthread_rwlock_rdlock(&m_region_rwlock);  // 加读锁

    // 查找国家
    std::map<std::string, std::map<std::string, EventMetric *>>::iterator itor = region_event_metrics->find(name);
    if (itor != region_event_metrics->end()) {  // 已存在
        // 查找这个国家下的app
        std::map<std::string, EventMetric *>::iterator itors = itor->second.find(app_name);
        if (itors != itor->second.end()) {        // 已存在
            itors->second->addEventMetric(size);  // bvar操作是线程安全的, 所以不需要加写锁.
            pthread_rwlock_unlock(&m_region_rwlock);
            return;
        }

        pthread_rwlock_unlock(&m_region_rwlock);  // 释放读锁
        pthread_rwlock_wrlock(&m_region_rwlock);  // 加写锁
        // 国家统计存在, 但app尚未存在: 先创建一个统计事件
        EventMetric *evn_metric = new EventMetric(app_name, int(count++));  // NOLINT
        // 再插入到app的统计信息
        itor->second.insert(std::make_pair(app_name, evn_metric));
        evn_metric->addEventMetric(size);
        pthread_rwlock_unlock(&m_region_rwlock);
        return;
    }

    // 释放读锁
    pthread_rwlock_unlock(&m_region_rwlock);
    // 加写锁
    pthread_rwlock_wrlock(&m_region_rwlock);

    // 先创建一个统计事件
    EventMetric *evn_metric = new EventMetric(app_name, int(count++));  // NOLINT
    // 再创建app的统计信息
    std::map<std::string, EventMetric *> temp;
    temp.insert(std::make_pair(app_name, evn_metric));
    // 最后插入到国家统计表
    region_event_metrics->insert(std::make_pair(name, temp));
    evn_metric->addEventMetric(size);

    pthread_rwlock_unlock(&m_region_rwlock);
}

void EventCounter::sendKafka(std::vector<std::string> &sendList, TYPE type) {
    if (m_is_test) {
        return;
    }
    string topic = "";
    switch (type) {
        case SEND_EVENT: {
            topic = EVENT_COUNTER_TOPIC;
            break;
        }
        case SEND_REGION: {
            topic = EVENT_REGION_COUNTER_TOPIC;
            break;
        }
        case SEND_SYSTEM: {
            topic = SYSTEM_REPORT_TOPIC;
            break;
        }
        case FE_METRIC: {
            topic = FE_METRIC_TOPIC;
            break;
        }
        case APP_TRAFFIC_METRIC: {
            topic = APP_TRAFFIC_METRIC_TOPIC;
            break;
        }
        case TOPIC_CLUSTER_LOSS_METRIC: {
            topic = TOPIC_CLUSTER_LOSS_METRIC_TOPIC;
            break;
        }
        default: {
            return;
        }
    }

    std::vector<std::string>::iterator itor = sendList.begin();
    for (; itor != sendList.end(); itor++) {
        m_kafkaClient->sendEvent(topic, (void *)itor->c_str(), itor->size(), NULL);  // NOLINT
    }
}

void EventCounter::addGeneralEventMetric(const std::string &topic, const unsigned int size) {
    addEventMetric(topic, size, false);
}

void EventCounter::addCommonEventMetric(const std::string &topic, const unsigned int size, const ResultCache &rCache) {
    addEventMetric(topic, size, false);
    vector<SubColumnResult>::const_iterator res_itor = rCache.Subs.begin();
    for (; res_itor != rCache.Subs.end(); res_itor++) {
        addEventMetric(topic + "_" + res_itor->FlagId, res_itor->SubResult.size(), true);
    }
}

void EventCounter::addRegionEventMetric(const std::string &region, const unsigned int size,
                                        const std::string &app_name) {
    addRegionEventMetric(region, size, false, app_name);
}

void EventCounter::sendEventMetric() {
    std::vector<std::string> sendKafkaList;
    extractSendList(sendKafkaList);
    if (m_is_send_kafka) {
        sendKafka(sendKafkaList, SEND_EVENT);
    }
}

void EventCounter::sendEventRegionMetric() {
    std::vector<std::string> sendRegionKafkaList;
    extractRegionSendList(sendRegionKafkaList);
    if (m_is_send_kafka) {
        sendKafka(sendRegionKafkaList, SEND_REGION);
    }
}

void EventCounter::AddFeMetrics(uint32_t fe_group_id, uint32_t app_id, uint32_t size) {
    // 0说明不是来自FE请求
    if (0 == fe_group_id) {
        return;
    }

    // fixed@2021/07/25: 用户传过来的app_id有很多个不同的值(估计是上报时没初始化或者其它错误), 这导致进程不断占用内存.
    // 所以, 要判断app_id是否存在, 如果不存在就统统改为0.
    if (!(::xxx::Singleton<AppidNameMapping>::get()->JudgeExist(app_id))) {
        app_id = 0;
    }

    // 加读锁: 因为EventMetric对象操作的bvar是线程安全的.
    pthread_rwlock_rdlock(&fe_rwlock_);

    // FE机房号存在
    map<uint32_t, map<uint32_t, EventMetric>>::iterator fe_iter = fe_metrics_.find(fe_group_id);
    if (fe_metrics_.end() != fe_iter) {
        // app_id存在
        map<uint32_t, EventMetric>::iterator app_iter = fe_iter->second.find(app_id);
        if (fe_iter->second.end() != app_iter) {
            // 增加本条统计信息: 操作bvar, 线程安全.
            app_iter->second.addEventMetric(size);
            // 释放读锁
            pthread_rwlock_unlock(&fe_rwlock_);
            return;
        }
    }

    // 存在以下两种情况:
    // 1) fe机房号存在, 但app_id不存在.
    // 2) fe机房号不存在.

    // 释放读锁
    pthread_rwlock_unlock(&fe_rwlock_);
    // 加写锁
    pthread_rwlock_wrlock(&fe_rwlock_);

    // 初始化
    fe_metrics_[fe_group_id][app_id].InitFeMetric(fe_group_id, app_id);
    // 增加本条统计信息
    fe_metrics_[fe_group_id][app_id].addEventMetric(size);

    // 释放写锁
    pthread_rwlock_unlock(&fe_rwlock_);
}

void EventCounter::AddAppTrafficMetrics(uint32_t group_id, uint32_t app_id, uint32_t size) {
    // 判断app_id是否存在, 如果不存在就统统改为0.
    if (!(::xxx::Singleton<AppidNameMapping>::get()->JudgeExist(app_id))) {
        app_id = 0;
    }

    // 加读锁: 因为EventMetric对象操作的bvar是线程安全的.
    pthread_rwlock_rdlock(&app_traffic_rwlock_);

    map<uint32_t, map<uint32_t, EventMetric>>::iterator gi_iter = app_traffic_metrics_.find(group_id);
    // 机房号存在
    if (app_traffic_metrics_.end() != gi_iter) {
        map<uint32_t, EventMetric>::iterator app_iter = gi_iter->second.find(app_id);
        // app_id存在
        if (gi_iter->second.end() != app_iter) {
            // 增加本条统计信息: 操作bvar, 线程安全.
            app_iter->second.addEventMetric(size);
            // 释放读锁
            pthread_rwlock_unlock(&app_traffic_rwlock_);
            return;
        }
    }

    // 存在以下两种情况:
    // 1) 机房号存在, 但app_id不存在.
    // 2) 机房号不存在.

    // 释放读锁
    pthread_rwlock_unlock(&app_traffic_rwlock_);
    // 加写锁
    pthread_rwlock_wrlock(&app_traffic_rwlock_);

    // 初始化
    app_traffic_metrics_[group_id][app_id].InitAppTrafficMetric(group_id, app_id);
    // 增加本条统计信息
    app_traffic_metrics_[group_id][app_id].addEventMetric(size);

    // 释放写锁
    pthread_rwlock_unlock(&app_traffic_rwlock_);
}

void EventCounter::AddTopicMultiClusterLossMetrics(const string &topic, uint32_t size) {
    // 加读锁: 因为EventMetric对象操作的bvar是线程安全的.
    pthread_rwlock_rdlock(&topic_cluster_loss_rwlock_);

    map<string, EventMetric>::iterator iter = topic_cluster_loss_metrics_.find(topic);
    // topic存在
    if (topic_cluster_loss_metrics_.end() != iter) {
        // 增加本条统计信息: 操作bvar, 线程安全.
        iter->second.addEventMetric(size);
        // 释放读锁
        pthread_rwlock_unlock(&topic_cluster_loss_rwlock_);
        return;
    }

    // 以下情况：topic不存在.

    // 释放读锁
    pthread_rwlock_unlock(&topic_cluster_loss_rwlock_);
    // 加写锁
    pthread_rwlock_wrlock(&topic_cluster_loss_rwlock_);

    // 初始化
    topic_cluster_loss_metrics_[topic].InitTopicClusterLossMetric(topic);
    // 增加本条统计信息: 操作bvar, 线程安全.
    topic_cluster_loss_metrics_[topic].addEventMetric(size);

    // 释放写锁
    pthread_rwlock_unlock(&topic_cluster_loss_rwlock_);
}

void EventCounter::SendFeMetricsToKafka() {
    // 不发送
    if (!m_is_send_kafka) {
        return;
    }

    // 统计数据的数组
    vector<string> metrics_vec;
    // FE机房号的个数
    int fe_group_id_num = 0;
    // 当前时间戳(单位秒)
    uint64_t timestamp = butil::gettimeofday_s();

    // pb控制json串的输出
    google::protobuf::util::JsonPrintOptions options;
    options.always_print_primitive_fields = true;  // 始终打印默认值的原始字段
    options.preserve_proto_field_names = true;  // 输出json中字段名与pb定义的一致(默认是驼峰式命名)

    // 读锁
    pthread_rwlock_rdlock(&fe_rwlock_);
    fe_group_id_num = fe_metrics_.size();

    // 遍历每个FE机房号
    for (const auto &fe_iter : fe_metrics_) {
        for (const auto &app_iter : fe_iter.second) {
            // 统计信息存于pb结构体
            xxx::FeMetrics pb_metrics;
            pb_metrics.set_fe_group_id(fe_iter.first);
            pb_metrics.set_app_id(app_iter.first);
            pb_metrics.set_count(app_iter.second.getMetricNumLastMin());  // 最近一分钟内的上报次数
            pb_metrics.set_size(app_iter.second.getMetricSizeLastMin());  // 最近一分钟内的上报大小
            pb_metrics.set_timestamp(timestamp);

            // pb -> json
            string json_metrics;
            google::protobuf::util::MessageToJsonString(pb_metrics, &json_metrics, options);

            // 添加到统计数据数组
            metrics_vec.push_back(json_metrics);
        }
    }

    // 解锁
    pthread_rwlock_unlock(&fe_rwlock_);

    LOG(INFO) << "FeMetrics: fe_group_id_num=" << fe_group_id_num;
    // 发送
    if (!metrics_vec.empty()) {
        sendKafka(metrics_vec, FE_METRIC);
    }
}

void EventCounter::SendAppTrafficMetricsToKafka() {
    // 不发送
    if (!m_is_send_kafka) {
        return;
    }

    // 统计数据的数组
    vector<string> metrics_vec;
    // 机房号的个数
    int group_id_num = 0;
    // 当前时间戳(单位秒)
    uint64_t timestamp = butil::gettimeofday_s();

    // pb控制json串的输出
    google::protobuf::util::JsonPrintOptions options;
    options.always_print_primitive_fields = true;  // 始终打印默认值的原始字段
    options.preserve_proto_field_names = true;  // 输出json中字段名与pb定义的一致(默认是驼峰式命名)

    // 读锁
    pthread_rwlock_rdlock(&app_traffic_rwlock_);
    group_id_num = app_traffic_metrics_.size();

    // 遍历每个机房号
    for (const auto &gi_iter : app_traffic_metrics_) {
        // 遍历每个app
        for (const auto &app_iter : gi_iter.second) {
            // 统计信息存于pb结构体
            xxx::AppTrafficMetrics pb_metrics;
            pb_metrics.set_group_id(gi_iter.first);
            pb_metrics.set_app_id(app_iter.first);
            pb_metrics.set_xxx_channel(Utils::s_rchannel);
            pb_metrics.set_count(app_iter.second.getMetricNumLastMin());  // 最近一分钟内的上报次数
            pb_metrics.set_size(app_iter.second.getMetricSizeLastMin());  // 最近一分钟内的上报大小
            pb_metrics.set_timestamp(timestamp);

            // pb -> json
            string json_metrics;
            google::protobuf::util::MessageToJsonString(pb_metrics, &json_metrics, options);

            // 添加到统计数据数组
            metrics_vec.push_back(json_metrics);
        }
    }

    // 解锁
    pthread_rwlock_unlock(&app_traffic_rwlock_);

    LOG(INFO) << "AppTrafficMetrics: group_id_num=" << group_id_num;
    // 发送
    if (!metrics_vec.empty()) {
        sendKafka(metrics_vec, APP_TRAFFIC_METRIC);
    }
}

void EventCounter::SendTopicMultiClusterLossMetricsToKafka() {
    // 不发送
    if (!m_is_send_kafka) {
        return;
    }

    // 统计数据的数组
    vector<string> metrics_vec;
    // topic的个数
    int topic_num = 0;
    // 当前时间戳(单位秒)
    uint64_t timestamp = butil::gettimeofday_s();

    // pb控制json串的输出
    google::protobuf::util::JsonPrintOptions options;
    options.always_print_primitive_fields = true;  // 始终打印默认值的原始字段
    options.preserve_proto_field_names = true;  // 输出json中字段名与pb定义的一致(默认是驼峰式命名)

    // 读锁
    pthread_rwlock_rdlock(&topic_cluster_loss_rwlock_);
    topic_num = topic_cluster_loss_metrics_.size();

    // 遍历每个topic
    for (const auto &iter : topic_cluster_loss_metrics_) {
        // 统计信息存于pb结构体
        xxx::TopicMultiClusterLossMetrics pb_metrics;
        pb_metrics.set_topic(iter.first);
        pb_metrics.set_xxx_channel(Utils::s_rchannel);
        pb_metrics.set_count(iter.second.getMetricNumLastMin());  // 最近一分钟内的上报次数
        pb_metrics.set_size(iter.second.getMetricSizeLastMin());  // 最近一分钟内的上报大小
        pb_metrics.set_timestamp(timestamp);

        // pb -> json
        string json_metrics;
        google::protobuf::util::MessageToJsonString(pb_metrics, &json_metrics, options);

        // 添加到统计数据数组
        metrics_vec.push_back(json_metrics);
    }

    // 解锁
    pthread_rwlock_unlock(&topic_cluster_loss_rwlock_);

    LOG(INFO) << "TopicClusterLossMetrics: topic_num=" << topic_num;
    // 发送
    if (!metrics_vec.empty()) {
        sendKafka(metrics_vec, TOPIC_CLUSTER_LOSS_METRIC);
    }
}

void EventCounter::sendSystemMetric() {
    std::vector<std::string> sendSystemKafkaList;
    extractSystemSendList(sendSystemKafkaList);
    if (m_is_send_kafka) {
        sendKafka(sendSystemKafkaList, SEND_SYSTEM);
    }
}

// 获取系统/proc/loadavg一分钟内的负载值
float EventCounter::process_load_average() {
    std::string ignore;
    float load_average;
    std::ifstream ifs("/proc/loadavg", std::ios_base::in);
    if (!ifs) {
        LOG(ERROR) << "open /proc/loadavg failed.";
        return 0;
    }
    ifs >> load_average >> ignore >> ignore >> ignore >> ignore;
    return load_average;
}

// 获取系统/proc/meminfo的内存使用值
float EventCounter::process_mem_usage() {
    std::string ignore;
    int64_t total, free, cache, buffer;
    float memory_usage;
    std::ifstream ifs("/proc/meminfo", std::ios_base::in);
    if (!ifs) {
        LOG(ERROR) << "open /proc/meminfo failed.";
        return 0;
    }
    ifs >> ignore >> total >> ignore >> ignore >> free >> ignore >> ignore >> ignore >> ignore >> ignore >> buffer >>
        ignore >> ignore >> cache >> ignore;
    memory_usage = 1.0 * (total - free - buffer - cache) / total;
    return memory_usage;
}

// 计算进程cpu占用率
float EventCounter::process_cpu_usage() {
    int64_t total_cpu_time_cur, proc_cpu_time_cur;
    total_cpu_time_cur = get_cpu_total_occupy();
    proc_cpu_time_cur  = get_cpu_proc_occupy();
    float cpu_usage    = 0.0;
    if (0 != total_cpu_time_cur - total_cpu_time_prev) {
        cpu_usage = 100.0 * (proc_cpu_time_cur - proc_cpu_time_prev) / (total_cpu_time_cur - total_cpu_time_prev);
    }
    // 获取机器核数
    int cpu_num         = boost::thread::hardware_concurrency();
    total_cpu_time_prev = total_cpu_time_cur;
    proc_cpu_time_prev  = proc_cpu_time_cur;
    return cpu_usage * cpu_num;
}

// 计算每次上报时间范围内系统cpu总使用时间
int64_t EventCounter::get_cpu_total_occupy() {
    std::string ignore;
    std::ifstream ifs("/proc/stat", std::ios_base::in);
    if (!ifs) {
        LOG(ERROR) << "open /proc/stat failed.";
        return 0;
    }
    int64_t user, nice, system, idle;
    ifs >> ignore >> user >> nice >> system >> idle;
    return (user + nice + system + idle);
}

// 计算每次上报时间范围内进程cpu总使用时间
int64_t EventCounter::get_cpu_proc_occupy() {
    std::string ignore;
    std::ifstream ifs("/proc/self/stat", std::ios_base::in);
    if (!ifs) {
        LOG(ERROR) << "open /proc/self/stat failed.";
        return 0;
    }
    int64_t utime, stime, cutime, cstime;
    ifs >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >> ignore >>
        ignore >> ignore >> utime >> stime >> cutime >> cstime;
    return (utime + stime + cutime + cstime);
}
