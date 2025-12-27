// Author: Larry Meng/UserLi
#pragma once

#include <butil/logging.h>

#include <librdkafka/rdkafka.h>
#include <librdkafka/rdkafkacpp.h>

#include <string>

using std::string;

namespace mq_cluster {

// 发送Kafka返回值
enum KafkaResponeAction {
    KAFKA_ACTION_SUCCESS,         // 成功
    KAFKA_ACTION_WAIT_QUOTA,      // 休眠重试, 用于集群发送配额不足的情况(发送时).
    KAFKA_ACTION_RETRY_ERROR,     // 可重试的错误
    KAFKA_ACTION_NOTRETRY_ERROR,  // 不可重试的错误
};

class KafkaEventCb;

/**
 * 单kafka客户端
 */
class SingleKafkaClient {
 public:
    // 构造与析构
    explicit SingleKafkaClient(int id) : kId(id), p_conf_(NULL), p_producer_(NULL), p_event_cb_(NULL) {}
    ~SingleKafkaClient();

    /**
     * @brief 初始化
     *
     * @param `brokers` kafka集群
     * @param `dr_cb`   消息回调器的指针
     * @param `queue_buffering_max_ms` librdkafka缓冲的时间
     * @param `batch_num_messages`     librdkafka缓冲的数目
     * @param `required_acks`          librdkafka的确认策略
     * @param `message_timeout`        消息回调最大的等待时间, 单位秒.
     *
     * @returns true : 成功
     *          false: 失败
     */
    bool Init(std::string brokers, RdKafka::DeliveryReportCb *dr_cb, int queue_buffering_max_ms, int batch_num_messages,
              int required_acks, int message_timeout);

    /**
     * @brief 向Kafka发送消息
     *
     * @param `topic_str`  topic字符串
     * @param `data`       要发送的数据起始地址
     * @param `size`       要发送的数据大小
     * @param `msg_opaque` 回调的参数
     * @param `p_b_cluster_unavailed` 发送失败时是否集群原因
     *
     * @returns 返回值的枚举
     */
    KafkaResponeAction SendEvent(const std::string &topic_str, void *data, size_t size, void *msg_opaque,
                                 bool *p_b_cluster_unavailed);

    /**
     * @brief 刷新librdkafka-producer句柄内部缓存队列，使得消息回调函数被触发。
     * 由线程(当前是)定期调用.
     *
     * @param `timeout_ms` specifies the maximum amount of time (in milliseconds) that
     *                     the call will block waiting for events.
     *                     For non-blocking calls, provide 0 as timeout_ms.
     *                     To wait indefinately for events, provide -1.
     */
    void Poll(int timeout_ms = 1000);

    // 程序退出是调用: 驱动内部缓存的消息发送到kafka.
    // the produce() method is asynchronous, it will only enqueue the message on
    // an internal queue for later transmission to the broker. So to make sure
    // all enqueued messages are actually produced to the broker you will need
    // to wait for the outq_len to reach zero, or simply use flush() that
    // abstracts this for you.
    void Flush();

 private:
    /**
     * @brief 针对单个 producer 句柄Flush的具体实现
     *
     * @param `p_producer` 单个 producer 句柄
     */
    void FlushImpl(RdKafka::Producer *p_producer);

 private:
    const int kId;

    RdKafka::Conf *p_conf_;
    RdKafka::Producer *p_producer_;

    KafkaEventCb *p_event_cb_;  // 事件回调指针(本类生成)
    string err_str_;

    // Flush操作尝试一定次数后退出，防止kafka有问题一直重试.
    static const int kFlushWaitForTime = 10;
};

}  // namespace mq_cluster
