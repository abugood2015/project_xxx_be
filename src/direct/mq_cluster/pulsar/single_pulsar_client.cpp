// Author: Larry Meng

#include "single_pulsar_client.h"
#include "pulsar_callback.h"

namespace mq_cluster {

// xxxLive通用打点的母Topic
#define xxxLIVE_PARENT_TOPIC "xxx_show_user_event"
// Likee通用打点的母Topic
#define LIKEE_PARENT_TOPIC "like_user_event"
// Indigo通用打点的母Topic
#define INDIGO_PARENT_TOPIC "indigo_show_user_event_62"

// xxxLive的AppName
#define xxxLIVE_APPNAME "xxxlive"
// Likee的AppName
#define LIKEE_APPNAME "like"
// Indigo的AppName
#define INDIGO_APPNAME "indigo"

const char *SinglePulsarClient::kPulsarTopicPrefix = "persistent://";
const char *SinglePulsarClient::kPulsarTopicSuffix = "/xxx/";
////////////////////////////////////////////////////////////////////////////////////////////////////
SinglePulsarClient::~SinglePulsarClient() {
    if (p_client_) {
        delete p_client_;
    }
    bthread_rwlock_destroy(&rw_lock_);
}

bool SinglePulsarClient::Init(const string &brokers, const xxx::pb3::xxxHttpBackendConf &conf,
                              PulsarCallback *p_callback) {
    conf_           = conf.pulsar_conf();
    p_callback_obj_ = p_callback;

    // 初始化客户端
    {
        pulsar::ClientConfiguration config = pulsar::ClientConfiguration();
        config.setIOThreads(0 == conf_.io_threads() ? boost::thread::hardware_concurrency() : conf_.io_threads());
        config.setMessageListenerThreads(0 == conf_.listener_threads() ? boost::thread::hardware_concurrency()
                                                                       : conf_.listener_threads());

        // 设置连接超时（集群挂掉时会尝试多次重连），默认10秒。
        if (0 != conf_.conn_timeout_ms()) {
            config.setConnectionTimeout(conf_.conn_timeout_ms());
        }
        // 设置操作超时（subscribe, create producer, close, unsubscribe），默认30秒。
        if (0 != conf_.op_timeout_s()) {
            config.setOperationTimeoutSeconds(conf_.op_timeout_s());
        }

        // 自定义日志
        config.setLogger(new BrpcLoggerFactory(pulsar::Logger::LEVEL_INFO));

        config.setAuth(pulsar::AuthToken::createWithToken(conf_.token()));
        p_client_ = new pulsar::Client(brokers, config);
    }

    producer_dict_.reserve(conf_.topics_num() < 1000 ? 1000 : conf_.topics_num());

    retry_code_.insert({pulsar::ResultTimeout, pulsar::ResultLookupError, pulsar::ResultConnectError,
                        pulsar::ResultReadError, pulsar::ResultServiceUnitNotReady, pulsar::ResultBrokerMetadataError});

    // xxx马甲包
    xxx_vest_.clear();
    for (int idx = 0; idx < conf.service_conf().xxx_vest_size(); idx++) {
        xxx_vest_.insert(conf.service_conf().xxx_vest(idx));
    }

    return true;
}

PulsarResponeAction SinglePulsarClient::SendEvent(const string &topic_str, uint32_t app_id, void *data, size_t size,
                                                  MqCallbackOpaque *msg_opaque, bool *p_b_cluster_unavailed) {
    *p_b_cluster_unavailed = true;
    // pulsar完整topic
    string pulsar_topic;
    bool b_existed;

    // 根据topic构造完整topic，并获取/生成producer句柄。
    pulsar::Result result = pulsar::ResultOk;
    pulsar::Producer *p_producer =
        GetProducerFromTopic(topic_str, app_id, &pulsar_topic, &result, &b_existed, p_b_cluster_unavailed);

    // 首先要判断app_id是否存在
    if (!b_existed) {
        return PULSAR_ACTION_APP_NOT_EXIST;
    }

    if (result != pulsar::ResultOk) {  // 句柄失败
        if (retry_code_.count(result)) {
            // 可重试错误
            return PULSAR_ACTION_RETRY_ERROR;
        } else {
            // 不可重试错误
            return PULSAR_ACTION_NOTRETRY_ERROR;
        }
    }

    // 构建消息
    pulsar::Message msg = pulsar::MessageBuilder().setContent(data, size).build();
    // 异步发送
    p_producer->sendAsync(msg, std::bind(&PulsarCallback::Callback, p_callback_obj_, std::placeholders::_1,
                                         std::placeholders::_2, msg_opaque));

    return PULSAR_ACTION_SUCCESS;
}

void SinglePulsarClient::Flush() {
    FlushImpl(producer_dict_);
    p_client_->close();
}
////////////////////////////////////////////////////////////////////////////////////////////////////
pulsar::Producer *SinglePulsarClient::GetProducerFromTopic(const string &topic_str, uint32_t app_id,
                                                           string *p_pulsar_topic, pulsar::Result *p_result,
                                                           bool *p_existed, bool *p_b_cluster_unavailed) {
    *p_b_cluster_unavailed = true;

    *p_existed = true;
    // 优化：若当前集群不可用，则直接返回失败，避免在此花时间等待。
    if (p_dynamic_sp_ && !(p_dynamic_sp_->ClusterAvailable())) {
        *p_result = pulsar::ResultTimeout;
        return nullptr;
    }

    // 构造pulsar完整topic
    PulsarTopicFromTopic(topic_str, app_id, p_pulsar_topic, p_existed);
    if (!(*p_existed)) {  // app_id不存在
        *p_b_cluster_unavailed = false;
        return nullptr;
    }

    // 先加读锁查找字典
    {
        bthread::rlock_guard rl(rw_lock_);
        auto search = producer_dict_.find(*p_pulsar_topic);
        if (producer_dict_.end() != search) {  // 已存在
            return search->second;
        }
    }

    // 优化：若当前集群不可用，则直接返回失败，避免在此花时间等待。
    if (p_dynamic_sp_ && !(p_dynamic_sp_->ClusterAvailable())) {
        *p_result = pulsar::ResultTimeout;
        return nullptr;
    }

    // 创建时可不用加锁
    pulsar::Producer *p_producer = CreateProducerImpl(*p_pulsar_topic, p_result);
    if (*p_result != pulsar::ResultOk) {
        if (pulsar::ResultAuthorizationError == *p_result || pulsar::ResultAuthenticationError == *p_result ||
            pulsar::ResultInvalidTopicName == *p_result || pulsar::ResultMessageTooBig == *p_result ||
            pulsar::ResultTopicNotFound == *p_result || pulsar::ResultNotAllowedError == *p_result) {
            *p_b_cluster_unavailed = false;
        }
        return nullptr;
    }

    {
        bthread::wlock_guard wl(rw_lock_);

        // 加锁后再次查找
        auto search = producer_dict_.find(*p_pulsar_topic);
        if (producer_dict_.end() != search) {  // 已存在
            delete p_producer;
            return search->second;
        }

        // 添加到字典
        producer_dict_.insert({*p_pulsar_topic, p_producer});
    }

    // 返回
    return p_producer;
}

string SinglePulsarClient::PulsarTopicFromTopic(const string &topic_str, uint32_t app_id, string *p_pulsar_topic,
                                                bool *p_existed) {
    string app_name = ::xxx::Singleton<AppidNameMapping>::get()->GetAppName(app_id, p_existed);

    // updated @2022/04/21: 在app_id不正确的情况下猜测三大App
    // added @2022/06/29: app_id=0的情况下也猜测.
    bool b_updated = false;
    if (!(*p_existed) || 0 == app_id) {
        if (0 == strncmp(topic_str.c_str(), xxxLIVE_PARENT_TOPIC, strlen(xxxLIVE_PARENT_TOPIC))) {
            bool b_extracted = false;
            // fixed @2022/06/09: 提取复用的app_id
            // 比如，xxx_show_user_event_66_010103001。
            // 要排除xxxlive的打点，比如xxx_show_user_event_010103001。
            const size_t kParentTopicLen = strlen(xxxLIVE_PARENT_TOPIC);
            if (topic_str.length() > kParentTopicLen && '_' == topic_str[kParentTopicLen]) {
                // 找到第二个'_'
                for (size_t pos = kParentTopicLen + 1; pos < topic_str.length(); ++pos) {
                    if ('_' == topic_str[pos]) {
                        b_extracted               = true;
                        string app_id_str         = topic_str.substr(kParentTopicLen + 1, pos - kParentTopicLen - 1);
                        uint32_t extracted_app_id = atoi(app_id_str.c_str());
                        app_name = ::xxx::Singleton<AppidNameMapping>::get()->GetAppName(app_id, p_existed);
                        LOG(INFO) << "extracted_app_id=" << extracted_app_id << "(" << app_id_str
                                  << ") topic=" << topic_str << " => app_name=" << app_name;
                    }
                }
            }
            if (!b_extracted) {
                app_name   = xxxLIVE_APPNAME;
                *p_existed = true;
                b_updated  = true;
            }
        } else if (0 == strncmp(topic_str.c_str(), LIKEE_PARENT_TOPIC, strlen(LIKEE_PARENT_TOPIC))) {
            app_name   = LIKEE_APPNAME;
            *p_existed = true;
            b_updated  = true;
        } else if (0 == strncmp(topic_str.c_str(), INDIGO_PARENT_TOPIC, strlen(INDIGO_PARENT_TOPIC))) {
            app_name   = INDIGO_APPNAME;
            *p_existed = true;
            b_updated  = true;
        }
        if (b_updated && *p_existed) {
            LOG(INFO) << "guess: app_id=" << app_id << " topic=" << topic_str << " => app_name=" << app_name;
        }
    }

    if (xxx_vest_.count(app_id)) {
        *p_existed = true;
        app_name   = "xxx";
    }

    *p_pulsar_topic = kPulsarTopicPrefix + app_name + kPulsarTopicSuffix + topic_str;
    return *p_pulsar_topic;
}

pulsar::Producer *SinglePulsarClient::CreateProducerImpl(const string &topic_str, pulsar::Result *p_result) {
    // 生成producer
    pulsar::Producer *p_producer = new pulsar::Producer();

    // 初始化配置
    pulsar::ProducerConfiguration conf;
    conf.setPartitionsRoutingMode(pulsar::ProducerConfiguration::PartitionsRoutingMode::RoundRobinDistribution);
    conf.setSendTimeout(conf_.send_timeout_ms());
    conf.setCompressionType(pulsar::CompressionLZ4);  // 默认都加上压缩了
    conf.setMaxPendingMessages(conf_.max_pending_messages());
    conf.setMaxPendingMessagesAcrossPartitions(conf_.max_pending_messages_across_partitions());
    conf.setBlockIfQueueFull(conf_.block_if_queue_full());
    conf.setBatchingEnabled(true);
    conf.setBatchingMaxMessages(conf_.batching_max_messages());
    conf.setBatchingMaxAllowedSizeInBytes(conf_.batching_max_allowed_size_in_bytes());
    conf.setBatchingMaxPublishDelayMs(conf_.batching_max_publish_delay_ms());

    // 创建
    *p_result = p_client_->createProducer(topic_str, conf, *p_producer);
    if (pulsar::ResultOk != *p_result) {  // 失败
        LOG(ERROR) << "pulsar-id=" << kId << " topic=" << topic_str
                   << " | Error creating producer: " << pulsar::strResult(*p_result);
        return nullptr;
    }

    return p_producer;
}

void SinglePulsarClient::FlushImpl(const std::unordered_map<string, pulsar::Producer *> &producer_dict) {
    bthread::rlock_guard rl(rw_lock_);
    for (const auto &pair : producer_dict) {
        pair.second->flush();
        pair.second->close();
    }
}

}  // namespace mq_cluster
