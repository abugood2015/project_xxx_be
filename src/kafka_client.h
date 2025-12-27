// Author: LarryMeng, User, User, User.
#pragma once

#include <butil/logging.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include <boost/thread/recursive_mutex.hpp>
#include <boost/thread/mutex.hpp>
#include <librdkafka/rdkafkacpp.h>
#include "kafka_pool.h"

// static bool run = true;

class statsDeliveryReportCb : public RdKafka::DeliveryReportCb {
 public:
    void dr_cb(RdKafka::Message &message) {  // NOLINT
        // log(Info,"Message delivery for (%u bytes): %s",message.len(),message.errstr().c_str());
    }
};

class statsEventCb : public RdKafka::EventCb {
 public:
    void event_cb(RdKafka::Event &event) {  // NOLINT
        switch (event.type()) {
            case RdKafka::Event::EVENT_ERROR:
                LOG(ERROR) << "ERROR (" << RdKafka::err2str(event.err()) << "): " << event.str();
                if (event.err() == RdKafka::ERR__ALL_BROKERS_DOWN)
                    // run = false;
                    break;

            case RdKafka::Event::EVENT_STATS:
                LOG(ERROR) << "\"STATS\": " << event.str();
                break;

            case RdKafka::Event::EVENT_LOG:
                LOG(ERROR) << "LOG-" << event.severity() << "-" << event.fac() << ": " << event.str();
                break;

            default:
                LOG(ERROR) << "EVENT " << event.type() << " (" << RdKafka::err2str(event.err()) << "): " << event.str();
                break;
        }
    }
};

class KafkaClient {
 public:
    KafkaClient();
    ~KafkaClient();
    KafkaClient(std::string brokers, bool is_compress);

    RdKafka::Conf *pConf;

    statsDeliveryReportCb *stats_dr_cb;
    statsEventCb *stats_event_cb;

    bool sendEvent(const std::string &topic_str, void *payload, size_t len, const std::string *key);

    boost::mutex m_lock;

 private:
    KafkaPool kafkaPool_;

    std::string m_errstr;
};

