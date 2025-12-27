// Author: LarryMeng/UserLi

#include "retry_try_thread.h"

namespace msg_retry {

RetryTryThread::RetryTryThread(int cluster_id, bool b_pulsar)
    : butil::SimpleThread("RetryTryThread-" + std::to_string(cluster_id))
    , mq_cluster::MqHandlerBase(cluster_id, false, false, b_pulsar)
    , b_slave_(false)
    , kMaxWaitingMsWhenNoFail(kDefaultMaxWaitingMsWhenNoFail)
    , curr_waiting_ms_when_no_fail_(0)
    , kRetryTrySendIntervalWhenClusterUnavailable(kDefaultRetryTrySendIntervalWhenClusterUnavailable)
    , kPendingSetDumpInterval(kDefaultPendingSetDumpInterval)
    , kLagPendingSetDumpInterval(kDefaultLagPendingSetDumpInterval)
    , curr_pending_set_dump_interval_(kPendingSetDumpInterval)
    , last_dump_ts_(butil::gettimeofday_s())
    , used_min_ptr_(0)
    , used_last_read_ptr_(0) {
    //
}

RetryTryThread::~RetryTryThread() {
    //
}

void RetryTryThread::Run() {
    while (b_running_) {
        // 存盘的处理
        HandleDump();

        std::shared_ptr<xxx::logutil::WalItem> p_item = Next();
        // 无失败数据项时，逐渐增加休眠时间，避免频繁对待处理集合加锁。
        if (!p_item) {
            curr_waiting_ms_when_no_fail_ += kMinWaitingMsWhenNoFail;
            if (curr_waiting_ms_when_no_fail_ > kMaxWaitingMsWhenNoFail) {
                curr_waiting_ms_when_no_fail_ = kMaxWaitingMsWhenNoFail;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(curr_waiting_ms_when_no_fail_));
            continue;
        }
        curr_waiting_ms_when_no_fail_ = 0;

        // 集群当前不可用时，以固定的速率发送。
        if (!p_dynamic_sp_->ClusterAvailable()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(kRetryTrySendIntervalWhenClusterUnavailable));
        }

        // 发往Pulsar集群
        if (bPulsar) {
            RetryThreadSendToPulsar(p_item);
        } else {  // 发往Kafka集群
            RetryThreadSendToKafka(p_item);
        }

    }  // while

    Flush();
    // 退出日志
    LOG(INFO) << "RetryTryThread Exit. cluster_id=" << kClusterId;
}

void RetryTryThread::Stop() {
    b_running_ = false;
    Join();
}
////////////////////////////////////////////////////////////////////////////////
void RetryTryThread::HandleDump() {
    // 根据是否有lag来决定检查的时间间隔
    if (0 == p_set_manager_->Size()) {
        if (kPendingSetDumpInterval != curr_pending_set_dump_interval_) {
            curr_pending_set_dump_interval_ = kPendingSetDumpInterval;
        }
    } else if (kLagPendingSetDumpInterval != curr_pending_set_dump_interval_) {
        curr_pending_set_dump_interval_ = kLagPendingSetDumpInterval;
    }

    int64_t det = butil::gettimeofday_s() - last_dump_ts_;
    if (det >= curr_pending_set_dump_interval_) {
        last_dump_ts_ = butil::gettimeofday_s();
        // 待处理集合的存盘
        p_set_manager_->DumpSet();
        // 删除min_offset之前的失败WAL文件
        uint64_t min_offset = p_set_manager_->GetMinOffset();
        if (min_offset > 0) {
            if (min_offset != used_min_ptr_) {
                p_wal_manager_->CheckPoint(min_offset);
                used_min_ptr_ = min_offset;
                LOG(INFO) << "cluster_id=" << kClusterId << " b_slave=" << (b_slave_ ? "true" : "false")
                          << " delete wal by min_ptr=" << min_offset;
            }
        } else if (0 == p_set_manager_->Size()) {
            // 当待处理集合为空时，应该根据last_read_ptr进行删除WAL文件。
            // 因为当待处理集合为空时，说明最近一次入offset集合以及之前的item已经被成功重传。
            uint64_t last_read_ptr = p_set_manager_->GetBufferLastReadOffset();
            if (last_read_ptr > 0 && last_read_ptr != used_last_read_ptr_) {
                p_wal_manager_->CheckPoint(last_read_ptr);
                used_last_read_ptr_ = last_read_ptr;
                LOG(INFO) << "cluster_id=" << kClusterId << " b_slave=" << (b_slave_ ? "true" : "false")
                          << " delete wal by last_read_ptr=" << last_read_ptr;
            }
        }
    }
}

std::shared_ptr<xxx::logutil::WalItem> RetryTryThread::Next() {
    // 失败集合当前为空
    if (failed_vec_.empty()) {
        // 从待处理集合拷贝
        p_set_manager_->GetFailed(&failed_vec_);
    }

    if (!failed_vec_.empty()) {
        std::shared_ptr<xxx::logutil::WalItem> p_item = *(failed_vec_.begin());
        failed_vec_.erase(failed_vec_.begin());
        return p_item;
    } else {
        return nullptr;
    }
}

}  // namespace msg_retry
