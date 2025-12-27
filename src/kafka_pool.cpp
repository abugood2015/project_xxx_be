#include "kafka_pool.h"
#include <stdexcept>
#include <butil/logging.h>

using std::string;

#define KAFKA_TIME_OUT 1000

typedef boost::recursive_mutex::scoped_lock scoped_lock;

RdKafka::Conf* KafkaPool::NULL_PTR;
RdKafka::Producer* KafkaPool::NULL_PTR2;

KafkaPool::KafkaPool() {}

KafkaPool::~KafkaPool() { Destroy(); }

void KafkaPool::Destroy() {
    LOG(INFO) << "KafkaPool::Destroy()";
    scoped_lock lock(m_mutex);

    RdKafka::Conf* conn;
    while (conns.size() > 0) {
        conn = conns.front();
        conns.pop();

        if (conn != NULL_PTR) {
            // TODO:
            // conn->close();
            delete conn;
            conn = NULL;
        }
    }

    /*
        RdKafka::Producer* conn;
        while(conns.size() > 0){
            conn = conns2.front();
            conns2.pop();

            if(conn != NULL_PTR2){
                //TODO:
                //conn->close();
                delete conn;
                conn = NULL;
            }
        }
    */
}

RdKafka::Conf* KafkaPool::CreateConnection(std::string brokers) {
    RdKafka::Conf* conf = RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL);
    std::string errstr  = "";
    conf->set("metadata.broker.list", brokers, errstr);
    return conf;
}

void KafkaPool::TerminateConnection(RdKafka::Conf* conf) {
    LOG(INFO) << "[KafkaPool::TerminateConnection]";
    if (conf != NULL_PTR) {
        LOG(INFO) << "[KafkaPool::TerminateConnection] 1";
        // TODO:
        delete conf;
        conf = NULL;
    }
}

RdKafka::Conf* KafkaPool::GetConnection(std::string brokers) {
    // log(Info, "[KafkaPool::GetConnection] conns.size = %u ", conns.size());

    RdKafka::Conf* conn;

    scoped_lock lock(m_mutex);

    if (conns.size() > 0) {
        conn = conns.front();
        conns.pop();

        if (!conn) {
            conn = this->CreateConnection(brokers);
        }

        return conn;
    } else {
        conn = this->CreateConnection(brokers);
        if (conn) {
            return conn;
        } else {
            return NULL_PTR;
        }
    }
}

void KafkaPool::ReleaseConnection(RdKafka::Conf* conf) {
    // log(Info, "[RdKafka::ConfPool::ReleaseConnection]");
    if (conf != NULL_PTR) {
        scoped_lock lock(m_mutex);
        conns.push(conf);
    }
}

RdKafka::Producer* KafkaPool::CreateProducer(RdKafka::Conf* conf) {
    std::string errstr          = "";
    RdKafka::Producer* producer = RdKafka::Producer::create(conf, errstr);
    return producer;
}

void KafkaPool::TerminateProducer(RdKafka::Producer* producer) {
    if (producer != NULL_PTR2) {
        // TODO:
        delete producer;
        producer = NULL;
    }
}

RdKafka::Producer* KafkaPool::GetProducer(RdKafka::Conf* conf) {
    // log(Info, "[KafkaPool::GetProducer] conns2.size = %u ", conns2.size());

    RdKafka::Producer* conn;

    scoped_lock lock(m_mutex);

    if (conns2.size() > 0) {
        conn = conns2.front();
        conns2.pop();

        if (!conn) {
            conn = this->CreateProducer(conf);
        }

        return conn;
    } else {
        conn = this->CreateProducer(conf);
        if (conn) {
            return conn;
        } else {
            return NULL_PTR2;
        }
    }
}

void KafkaPool::ReleaseProducer(RdKafka::Producer* producer) {
    // log(Info, "[RdKafka::ConfPool::ReleaseProducer]");
    if (producer != NULL_PTR2) {
        scoped_lock lock(m_mutex);
        conns2.push(producer);
    }
}

