// Author: Larry Meng/UserLi

#include "single_kafka_client.h"
#include "kafka_callback.h"

#include <utility>

namespace mq_cluster {

SingleKafkaClient::~SingleKafkaClient() {
    if (p_event_cb_) delete p_event_cb_;
    if (p_producer_) delete p_producer_;
    if (p_conf_) delete p_conf_;
}

bool SingleKafkaClient::Init(std::string brokers, RdKafka::DeliveryReportCb *dr_cb, int queue_buffering_max_ms,
                             int batch_num_messages, int required_acks, int message_timeout) {
    p_conf_     = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);
    p_event_cb_ = new KafkaEventCb();
    err_str_    = "";

    // 设置两种回调
    p_conf_->set("event_cb", p_event_cb_, err_str_);
    if (dr_cb) p_conf_->set("dr_cb", dr_cb, err_str_);

    // added by larry
    {
        char sz_buf[32];
        snprintf(sz_buf, sizeof(sz_buf), "%d", queue_buffering_max_ms);
        p_conf_->set("linger.ms", sz_buf, err_str_);

        snprintf(sz_buf, sizeof(sz_buf), "%d", batch_num_messages);
        p_conf_->set("batch.num.messages", sz_buf, err_str_);

        // 生产数据需要收到ack数据
        snprintf(sz_buf, sizeof(sz_buf), "%d", required_acks);
        p_conf_->set("request.required.acks", sz_buf, err_str_);

        // 设置回调等待的最大时间(单位毫秒), 默认是5分钟.
        if (message_timeout > 0) {
            snprintf(sz_buf, sizeof(sz_buf), "%d", message_timeout * 1000);
            p_conf_->set("message.timeout.ms", sz_buf, err_str_);
        }

        // 默认都开启lz4压缩
        p_conf_->set("compression.codec", "lz4", err_str_);
    }

    // 设置kafka发送集群
    p_conf_->set("metadata.broker.list", brokers, err_str_);

    // 生成producer
    p_producer_ = RdKafka::Producer::create(p_conf_, err_str_);
    if (!p_producer_) {
        return false;
    }

    return true;
}

KafkaResponeAction SingleKafkaClient::SendEvent(const std::string &topic_str, void *data, size_t size, void *msg_opaque,
                                                bool *p_b_cluster_unavailed) {
    *p_b_cluster_unavailed = true;
    RdKafka::Topic *topic  = RdKafka::Topic::create(p_producer_, topic_str, NULL, err_str_);
    if (!topic) {
        LOG(ERROR) << "kafka-id=" << kId << " Failed to create topic=" << topic_str << ": "
                   << rd_kafka_err2str(rd_kafka_last_error());
        return KAFKA_ACTION_NOTRETRY_ERROR;
    }

    RdKafka::ErrorCode resp = p_producer_->produce(topic, RdKafka::Topic::PARTITION_UA, RdKafka::Producer::RK_MSG_COPY,
                                                   data, size, NULL, msg_opaque);

    KafkaResponeAction ret_action;
    bool success = false;
    switch (resp) {
        case RdKafka::ERR_NO_ERROR:
            // 正常进入待发队列，opaque交由callback释放.
            ret_action = KAFKA_ACTION_SUCCESS;
            success    = true;
            break;
        case RdKafka::ERR__QUEUE_FULL:
            // fixed @2020/06/09: 队列满避免重试, 否则流程就被卡主了.
            ret_action = KAFKA_ACTION_RETRY_ERROR;
            break;
        case RdKafka::ERR__UNKNOWN_PARTITION:
            *p_b_cluster_unavailed = false;
            // 指定发送分区时分区不存在
            ret_action = KAFKA_ACTION_NOTRETRY_ERROR;
            break;
        case RdKafka::ERR__UNKNOWN_TOPIC:
            *p_b_cluster_unavailed = false;
            // topic不存在
            ret_action = KAFKA_ACTION_NOTRETRY_ERROR;
            break;
        case RdKafka::ERR_MSG_SIZE_TOO_LARGE:
            *p_b_cluster_unavailed = false;
            ret_action             = KAFKA_ACTION_NOTRETRY_ERROR;
            break;
        default:
            ret_action = KAFKA_ACTION_RETRY_ERROR;
    }
    // 无论成功与否都要poll一下
    p_producer_->poll(0);

    if (!success) {
        LOG(ERROR) << "kafka-id=" << kId << " Failed to produce to topic=" << topic_str << ": "
                   << rd_kafka_err2str(rd_kafka_last_error());
    }

    delete topic;
    return ret_action;
}

void SingleKafkaClient::Poll(int timeout_ms) {
    if (p_producer_) {
        p_producer_->poll(timeout_ms);
    }
}

void SingleKafkaClient::Flush() {
    if (p_producer_) {
        FlushImpl(p_producer_);
    }
}
////////////////////////////////////////////////////////////////////////////////
void SingleKafkaClient::FlushImpl(RdKafka::Producer *p_producer) {
    int retry = 0;

    // 尝试一定次数后退出，防止kafka有问题一直重试
    while (p_producer->outq_len() > 0 && retry < kFlushWaitForTime) {
        p_producer->poll(1000);
        retry++;
    }
}

}  // namespace mq_cluster
