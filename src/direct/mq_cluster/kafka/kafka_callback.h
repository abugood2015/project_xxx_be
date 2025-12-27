// Author: Larry Meng/UserLi
#pragma once

#include <butil/logging.h>
#include <librdkafka/rdkafkacpp.h>

#include <memory>

#include "mq_cluster/mq_callback_base.h"

namespace mq_cluster {

/**
 * Kafka的消息回调器
 */
class KafkaCallback : public MqCallbackBase, public RdKafka::DeliveryReportCb {
 public:
    // 继承构造
    using MqCallbackBase::MqCallbackBase;

    /**
     * @brief 消息回调函数
     *
     * @param `message` 消息
     */
    virtual void dr_cb(RdKafka::Message &message);  // NOLINT
};

/**
 * Kafka的事件回调器
 */
class KafkaEventCb : public RdKafka::EventCb {
 public:
    void event_cb(RdKafka::Event &event) {  // NOLINT
        // 打印kafka相关事件消息
        switch (event.type()) {
            case RdKafka::Event::EVENT_ERROR:
                LOG(ERROR) << "EVENT_ERROR(" << RdKafka::err2str(event.err()) << "): " << event.str();
                if (event.err() == RdKafka::ERR__ALL_BROKERS_DOWN) LOG(ERROR) << "EVENT_ERROR: ALL BROKERS DOWN";
                break;
            case RdKafka::Event::EVENT_STATS:
                LOG(ERROR) << "EVENT_STATS: " << event.str();
                break;

            case RdKafka::Event::EVENT_LOG:
                LOG(ERROR) << "EVENT_LOG-" << event.severity() << "-" << event.fac() << ": " << event.str();
                break;

            default:
                LOG(ERROR) << "EVENT_THROTTLE(" << RdKafka::err2str(event.err()) << "): " << event.str();
                break;
        }
    }
};

}  // namespace mq_cluster
