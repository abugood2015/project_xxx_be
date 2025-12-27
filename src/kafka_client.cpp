// Author: LarryMeng, User, User, User.
#include "kafka_client.h"

using boost::shared_ptr;

// const uint32_t INTERVAL = 100;

KafkaClient::KafkaClient(std::string brokers, bool is_compress) {
    pConf = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);

    m_errstr = "";

    stats_event_cb = new statsEventCb();
    pConf->set("event_cb", stats_event_cb, m_errstr);

    stats_dr_cb = new statsDeliveryReportCb();
    pConf->set("dr_cb", stats_dr_cb, m_errstr);

    pConf->set("metadata.broker.list", brokers, m_errstr);

    if (is_compress) {
        pConf->set("compression.codec", "lz4", m_errstr);
    }
}

KafkaClient::KafkaClient() {
    pConf = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);

    m_errstr = "";

    stats_event_cb = new statsEventCb();
    pConf->set("event_cb", stats_event_cb, m_errstr);

    stats_dr_cb = new statsDeliveryReportCb();
    pConf->set("dr_cb", stats_dr_cb, m_errstr);

    pConf->set("metadata.broker.list", "kafka1:9092,kafka2:9092,kafka3:9092,kafka4:9092,kafka5:9092,kafka6:9092",
               m_errstr);
}

KafkaClient::~KafkaClient() {
    if (stats_dr_cb) delete stats_dr_cb;
    if (stats_event_cb) delete stats_event_cb;
    if (pConf) delete pConf;

    LOG(INFO) << "KafkaClient::~KafkaClient()";
}

bool KafkaClient::sendEvent(const std::string& topic_str, void* payload, size_t len, const std::string* key) {
    bool ret = false;

    RdKafka::Producer* producer = kafkaPool_.NULL_PTR2;

    producer = kafkaPool_.GetProducer(pConf);
    if (producer == kafkaPool_.NULL_PTR2 || producer == 0x0) {
        LOG(INFO) << "kafka GetProducer NULL";
        return false;
    }

    RdKafka::Topic* topic = RdKafka::Topic::create(producer, topic_str, NULL, m_errstr);

    // log(Info, "KafkaClient SendEvent, topic=%s", topic_str.c_str());
    RdKafka::ErrorCode resp =
        producer->produce(topic, RdKafka::Topic::PARTITION_UA, RdKafka::Producer::RK_MSG_COPY, payload, len, key, NULL);
    if (resp != RdKafka::ERR_NO_ERROR) {
        LOG(ERROR) << "Produce failed: " << RdKafka::err2str(resp);
        return false;
    } else {
        // log(Info,"Produced message (%u bytes)",data.size());
    }

    producer->poll(0);

    delete topic;
    topic = NULL;

    ret = true;
    kafkaPool_.ReleaseProducer(producer);

    return ret;
}

