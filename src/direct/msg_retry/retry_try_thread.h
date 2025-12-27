// Author: LarryMeng/UserLi
#pragma once

#include <butil/logging.h>
#include <butil/threading/simple_thread.h>
#include <butil/time.h>

#include <memory>
#include <string>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include <vector>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "mq_cluster/mq_handler_base.h"

namespace msg_retry {

/**
 * 重传重试线程
 *
 * 具体的设计：
 * http://wiki.xxx.com:8080/pages/viewpage.action?pageId=1124434361
 */
class RetryTryThread : public mq_cluster::MqHandlerBase, public butil::SimpleThread {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id` Kafka/Pulsar集群id
     * @param `b_pulsar`   true: Pulsar集群; false: Kafka集群.
     */
    RetryTryThread(int cluster_id, bool b_pulsar);
    // 析构
    ~RetryTryThread();

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop();

    // 副集群模式
    void SetSlaved() {
        b_slave_                        = true;
        curr_pending_set_dump_interval_ = kLagPendingSetDumpInterval;
    }

 protected:
    /**
     * @brief 子类具体的初始化
     */
    virtual void InitImpl() {
        if (0 != conf_.max_waiting_ms_when_no_fail()) {
            const_cast<int &>(kMaxWaitingMsWhenNoFail) = conf_.max_waiting_ms_when_no_fail();
        }

        if (0 != conf_.retry_try_send_interval_when_cluster_unavailable()) {
            const_cast<int &>(kRetryTrySendIntervalWhenClusterUnavailable) =
                conf_.retry_try_send_interval_when_cluster_unavailable();
        }

        if (0 != conf_.pending_set_dump_interval()) {
            const_cast<int &>(kPendingSetDumpInterval) = conf_.pending_set_dump_interval();
        }
        if (0 != conf_.pending_set_dump_interval_lag()) {
            const_cast<int &>(kLagPendingSetDumpInterval) = conf_.pending_set_dump_interval_lag();
        }

        curr_pending_set_dump_interval_ = kPendingSetDumpInterval;
    }

 private:
    /**
     * @brief 获取下一个失败的数据项
     *
     * @returns nullptr表示当前没有失败数据项
     */
    void HandleDump();

    /**
     * @brief 获取下一个失败的数据项
     *
     * @returns nullptr表示当前没有失败数据项
     */
    std::shared_ptr<xxx::logutil::WalItem> Next();

 private:
    // 是否副集群
    bool b_slave_;
    // 当待处理集合无失败数据项时最小的等待时间，单位毫秒。
    static const int kMinWaitingMsWhenNoFail = 10;
    // 当待处理集合无失败数据项时最大的等待时间，单位毫秒。
    const int kMaxWaitingMsWhenNoFail;
    // 当待处理集合无失败数据项时默认最大的等待时间，单位毫秒。
    static const int kDefaultMaxWaitingMsWhenNoFail = 1300;
    // 当前待处理集合无失败数据项时的等待时间，单位毫秒。
    int curr_waiting_ms_when_no_fail_;

    // 集群不可用时重传重试线程发送的默认时间间隔，单位毫秒。
    static const int kDefaultRetryTrySendIntervalWhenClusterUnavailable = 500;
    // 集群不可用时重传重试线程发送的时间间隔，单位毫秒。
    const int kRetryTrySendIntervalWhenClusterUnavailable;

    // 待处理集合存盘默认时间间隔，单位秒。
    const int kDefaultPendingSetDumpInterval = 30;
    // 存在lag情况下待处理集合存盘默认时间间隔，单位秒。
    const int kDefaultLagPendingSetDumpInterval = 3;
    // 待处理集合存盘时间间隔，单位秒。
    const int kPendingSetDumpInterval;
    // 存在lag情况下待处理集合存盘时间间隔，单位秒。
    const int kLagPendingSetDumpInterval;
    // 当前的待处理集合存盘时间间隔，单位秒。
    int curr_pending_set_dump_interval_;
    // 最近一次存盘的时间戳
    int64_t last_dump_ts_;

    // 记录上次用于删除wal文件的min_ptr，避免多次重复删除。
    uint64_t used_min_ptr_;
    // 记录上次用于删除wal文件的last_read_ptr，避免多次重复删除。
    uint64_t used_last_read_ptr_;

    // 失败集合
    std::vector<std::shared_ptr<xxx::logutil::WalItem>> failed_vec_;
};

}  // namespace msg_retry
