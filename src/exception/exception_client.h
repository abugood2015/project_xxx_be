// Author: Larry Meng
#pragma once

#include <butil/logging.h>
#include <butil/base64.h>
#include <pulsar/Client.h>
#include <pulsar/ClientConfiguration.h>
#include <fmt/core.h>
#include <boost/lexical_cast.hpp>

#include <map>
#include <memory>
#include <thread>
#include <string>

#include "encoder/encoder_streamer.h"
#include "encoder/serializer.h"
#include "encoder/writer.h"

#include "logutil.pb.h"
#include "tools/utility.h"
#include "tools/utils.h"
#include "server_config.pb.h"

using std::map;
using std::string;

/**
 * Pulsar的回调器
 */
class ExceptionCallback {
 public:
    // 构造与析构
    ExceptionCallback()  = default;
    ~ExceptionCallback() = default;

    /**
     * @brief Pulsar的回调函数
     *
     * @param `result`     回调的结果, 用于标识成功与否.
     * @param `msg_id`
     */
    void Callback(pulsar::Result result, const pulsar::MessageId &msg_id);
};

/**
 * @class ExceptionClient
 * @brief 异常数据收集
 *
 */
class ExceptionClient {
 public:
    // 构造与析构
    ExceptionClient() = default;
    ~ExceptionClient() {}

    /**
     * @brief 初始化
     *
     * @param `conf`       相关的配置
     *
     */
    bool Init(const xxx::pb3::PulsarConf &pulsar_conf);

    /**
     * @brief 退出
     */
    void Stop() {
        p_producer_->flush();
        p_client_->close();
    }

    /**
     * @brief 收集异常数据
     *
     * @param data 异常数据
     * @param reason 异常原因
     * @param topic 消息topic
     */
    // void CollectException(std::shared_ptr<xxx::logutil::WalOutput> item, const std::string &reason);

    /**
     * @brief 收集异常数据
     *
     * @param `topic`         消息topic
     * @param `payload`       异常数据
     * @param `reason`        异常原因
     * @param `mq_cluster_id` 所在的消息队列集群id
     */
    void CollectException(const std::string &topic, const std::string &payload, const std::string &reason,
                          int mq_cluster_id);

    /**
     * @brief 收集FailedItem体积过大的异常数据
     *
     * @param `topic`         消息topic
     * @param `payload`       异常数据
     */
    void CollectExceptionOfFailedItem(const std::string &topic, const std::string &payload);

    /**
     * @brief 收集xxx进程内部统计数据
     *
     * @param `tag`      具体的统计项名称
     * @param `data`     数据字段，不同的统计项对应不同的数据格式，可为json或者base64等。
     * @param `app_id`   所属的项目id
     * @param `uri`      上报事件的标识
     * @param `topic`    事件的topic名称
     * @param `reserve1` 保留字段1，用于扩展，方便查询。
     * @param `reserve2` 保留字段2，用于扩展，方便查询。
     * @param `reserve3` 保留字段3，用于扩展，方便查询。
     * @param `reservex` 公共字段， 用于扩展。
     */
    void CollectxxxProcessInnerStats(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                       const string &topic) {
        map<string, string> reservex;
        CollectxxxProcessInnerStatsX(tag, data, app_id, uri, topic, "", "", "", reservex);
    }
    void CollectxxxProcessInnerStats1(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                        const string &topic, const string &reserve1) {
        map<string, string> reservex;
        CollectxxxProcessInnerStatsX(tag, data, app_id, uri, topic, reserve1, "", "", reservex);
    }
    void CollectxxxProcessInnerStats2(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                        const string &topic, const string &reserve1, const string &reserve2) {
        map<string, string> reservex;
        CollectxxxProcessInnerStatsX(tag, data, app_id, uri, topic, reserve1, reserve2, "", reservex);
    }
    void CollectxxxProcessInnerStats3(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                        const string &topic, const string &reserve1, const string &reserve2,
                                        const string &reserve3) {
        map<string, string> reservex;
        CollectxxxProcessInnerStatsX(tag, data, app_id, uri, topic, reserve1, reserve2, reserve3, reservex);
    }
    void CollectxxxProcessInnerStatsX(const char *tag, const string &data, uint32_t app_id, URI_TYPE uri,
                                        const string &topic, const string &reserve1, const string &reserve2,
                                        const string &reserve3, const map<string, string> &reservex);

 public:
    // 统计项的枚举
    static const char *kTagException;      // 异常数据
    static const char *kTagLargerPackage;  // 包过大

    // 异常数据原因的枚举
    static const char *kExceptionReasonOfWriteDiskFailed;      // 存盘失败
    static const char *kExceptionReasonOfRetryReachedLimit;    // 重传超限
    static const char *kExceptionReasonOfKafkaNotRetryError;   // Kafka不可重试错误
    static const char *kExceptionReasonOfPulsarNotRetryError;  // Pulsar不可重试错误
    static const char *kExceptionReasonOfFailedItemTooBig;     // FailedItem体积过大
    static const char *kExceptionReasonOfAppIdNotExisted;      // app_id不存在

 private:
    xxx::pb3::PulsarConf pulsar_conf_;  // pulsar配置

    // xxx进程内部统计
    std::shared_ptr<pulsar::Client> p_client_;      // Pulsar客户端的指针
    std::shared_ptr<pulsar::Producer> p_producer_;  // producer指针
    ExceptionCallback callback_obj_;                // 回调器

    // 本地ip
    string local_ip_;
};
