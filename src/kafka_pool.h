#ifndef SRC_KAFKAPOOL_H_
#define SRC_KAFKAPOOL_H_

#include <librdkafka/rdkafkacpp.h>
#include <boost/thread/recursive_mutex.hpp>
#include <string>
#include <queue>

using boost::shared_ptr;

class KafkaPool {
 private:
    std::queue<RdKafka::Conf*> conns;
    boost::recursive_mutex m_mutex;

    RdKafka::Conf* CreateConnection(std::string brokers);

    RdKafka::Producer* CreateProducer(RdKafka::Conf* conf);

 public:
    static RdKafka::Conf* NULL_PTR;

    KafkaPool();

    ~KafkaPool();

    void Destroy();

    RdKafka::Conf* GetConnection(std::string brokers);

    void TerminateConnection(RdKafka::Conf* conf);

    void ReleaseConnection(RdKafka::Conf* conf);

    std::queue<RdKafka::Producer*> conns2;

    static RdKafka::Producer* NULL_PTR2;

    RdKafka::Producer* GetProducer(RdKafka::Conf* conf);

    void TerminateProducer(RdKafka::Producer* producer);

    void ReleaseProducer(RdKafka::Producer* producer);
};

#endif
