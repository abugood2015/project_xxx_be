// Author: Larry Meng

#include "exception_client.h"

void ExceptionCallback::Callback(pulsar::Result result, const pulsar::MessageId &msg_id) {
    // 成功投递到pulsar
    if (pulsar::ResultOk == result) {
    } else {
        LOG(WARNING) << "Exception data send failed, callback result: " << pulsar::strResult(result);
    }
}
////////////////////////////////////////////////////////////////////////////////////////////////////
const char *ExceptionClient::kTagException     = "exception";
const char *ExceptionClient::kTagLargerPackage = "larger-package";

const char *ExceptionClient::kExceptionReasonOfWriteDiskFailed     = "WRITE_DISK_FAILED";
const char *ExceptionClient::kExceptionReasonOfRetryReachedLimit   = "RETRY_REACHED_LIMIT";
const char *ExceptionClient::kExceptionReasonOfKafkaNotRetryError  = "KAFKA_NOTRETR_ERROR";
const char *ExceptionClient::kExceptionReasonOfPulsarNotRetryError = "PULSAR_NOTRETR_ERROR";
const char *ExceptionClient::kExceptionReasonOfFailedItemTooBig    = "FAILED_ITEM_TOO_BIG";
const char *ExceptionClient::kExceptionReasonOfAppIdNotExisted     = "APPID_NOT_EXIST";

bool ExceptionClient::Init(const xxx::pb3::PulsarConf &pulsar_conf) {
    pulsar_conf_ = pulsar_conf;
    local_ip_    = getlocalip();

    // 初始化客户端
    {
        pulsar::ClientConfiguration config = pulsar::ClientConfiguration();
        config.setIOThreads(0 == pulsar_conf_.io_threads() ? std::thread::hardware_concurrency()
                                                           : pulsar_conf_.io_threads());
        config.setMessageListenerThreads(0 == pulsar_conf_.listener_threads() ? std::thread::hardware_concurrency()
                                                                              : pulsar_conf_.listener_threads());
        config.setAuth(pulsar::AuthToken::createWithToken(pulsar_conf_.token()));

        p_client_ = std::make_shared<pulsar::Client>(pulsar_conf_.xxx_process_inner_stats_brokers(), config);
    }

    // 初始化producer
    {
        p_producer_ = std::make_shared<pulsar::Producer>();

        // 初始化配置
        pulsar::ProducerConfiguration conf;
        conf.setPartitionsRoutingMode(pulsar::ProducerConfiguration::PartitionsRoutingMode::RoundRobinDistribution);
        conf.setSendTimeout(pulsar_conf_.send_timeout_ms());
        conf.setCompressionType(pulsar::CompressionLZ4);  // 默认都加上压缩了
        conf.setMaxPendingMessages(pulsar_conf_.max_pending_messages());
        conf.setMaxPendingMessagesAcrossPartitions(pulsar_conf_.max_pending_messages_across_partitions());
        conf.setBlockIfQueueFull(pulsar_conf_.block_if_queue_full());
        conf.setBatchingEnabled(true);
        conf.setBatchingMaxMessages(pulsar_conf_.batching_max_messages());
        conf.setBatchingMaxAllowedSizeInBytes(pulsar_conf_.batching_max_allowed_size_in_bytes());
        conf.setBatchingMaxPublishDelayMs(pulsar_conf_.batching_max_publish_delay_ms());

        // 创建
        pulsar::Result result =
            p_client_->createProducer(pulsar_conf_.xxx_process_inner_stats_topic(), conf, *p_producer_);
        if (pulsar::ResultOk != result) {
            LOG(ERROR) << "topic=" << pulsar_conf_.xxx_process_inner_stats_topic()
                       << " | Error creating producer: " << pulsar::strResult(result);
            return false;
        }
    }

    return true;
}

// void ExceptionClient::CollectException(std::shared_ptr<xxx::logutil::WalOutput> item, const std::string &reason) {
//     string encode_data;
//     butil::Base64Encode(item->payload(), &encode_data);
//
//     // 统一使用统计接口
//     CollectxxxProcessInnerStats1(kTagException, encode_data, item->app_id(), 0, item->topic(), reason);
// }

void ExceptionClient::CollectException(const std::string &topic, const std::string &payload, const std::string &reason,
                                       int mq_cluster_id) {
    string encode_data;
    butil::Base64Encode(payload, &encode_data);

    // 统一使用统计接口
    CollectxxxProcessInnerStats2(kTagException, encode_data, 0, 0, topic, reason, std::to_string(mq_cluster_id));
}

void ExceptionClient::CollectExceptionOfFailedItem(const std::string &topic, const std::string &payload) {
    string encode_data;
    butil::Base64Encode(payload, &encode_data);

    // 统一使用统计接口
    CollectxxxProcessInnerStats1(kTagException, encode_data, 0, 0, topic, kExceptionReasonOfFailedItemTooBig);
}

void ExceptionClient::CollectxxxProcessInnerStatsX(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                                     const string &topic, const string &reserve1,
                                                     const string &reserve2, const string &reserve3,
                                                     const map<string, string> &reservex) {
    // 当前时间戳
    time_t now     = time(NULL);
    std::string ts = boost::lexical_cast<std::string>(now) + "000";

    // map->json
    string mapstr("");
    {
        for (map<string, string>::const_iterator itor = reservex.begin(); itor != reservex.end(); itor++) {
            if (reservex.begin() == itor) {
                mapstr.reserve(reservex.size() * (itor->first.size() + itor->second.size() + 7));
            } else {
                mapstr += ",";
            }
            mapstr += fmt::format("\"{}\":\"{}\"", Utils::string2Json(itor->first), Utils::string2Json(itor->second));
        }
    }

    // 构建发往消息队列的消息
    string raw_msg = fmt::format(
        "{{\"rip\":\"{}\",\"rtime\":\"{}\",\"rchannel\":\"{}\",\"be_time\":{},\"be_ip\":\"{}\",\"tag\":\"{}\",\"data\":"
        "\"{}\",\"app_id\":{},\"uri\":{},\"topic\":\"{}\",\"reserve1\":\"{}\",\"reserve2\":\"{}\",\"reserve3\":\"{}\","
        "\"reservex\":{{{}}}}}",
        local_ip_, timestamptodate(now), Utils::s_rchannel, now, local_ip_, tag, Utils::string2Json(data), app_id, uri,
        topic, Utils::string2Json(reserve1), Utils::string2Json(reserve2), Utils::string2Json(reserve3), mapstr);

    // 序列化成kafka channel格式: 即带上二进制格式的flume头
    std::ostringstream oss;
    encoder::OStringStreamer os(oss);
    encoder::Serializer<encoder::Writer> ss(os);
    ss.writeMapBlock(2);                          // 写入Map头，并且包含2个key
    ss.writeString("topic");                      // 写入Map的key："topic"
    ss.writeString("xxx_process_inner_stats");  // 写入topic的具体值
    ss.writeString("timestamp");                  // 写入Map的key："timestamp"
    ss.writeString(ts);                           // 写入timestamp的具体值
    ss.writeMapEnd();                             // 写入Map头的尾部
    ss.writeString(raw_msg);                      // 写入消息体
                                                  //
    // 构建pulsar消息
    pulsar::Message pulsar_msg =
        pulsar::MessageBuilder()
            .setContent(static_cast<void *>(const_cast<char *>(os.getRealStreamer().str().c_str())),
                        os.getRealStreamer().str().size())
            .build();

    // 发送
    p_producer_->sendAsync(pulsar_msg, std::bind(&ExceptionCallback::Callback, &callback_obj_, std::placeholders::_1,
                                                 std::placeholders::_2));
}
