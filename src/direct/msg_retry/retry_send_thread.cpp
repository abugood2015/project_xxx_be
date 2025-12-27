// Author: LarryMeng/UserLi

#include "retry_send_thread.h"

namespace msg_retry {

RetrySendThread::RetrySendThread(int cluster_id, bool b_pulsar)
    : butil::SimpleThread("RetrySendThread-" + std::to_string(cluster_id))
    , mq_cluster::MqHandlerBase(cluster_id, false, true, b_pulsar)
    , kPendingSetCapacity(kDefaultPendingSetCapacity) {
    //
}

RetrySendThread::~RetrySendThread() {
    //
}

void RetrySendThread::Run() {
    std::shared_ptr<xxx::logutil::WalItem> p_item = nullptr;

    while (b_running_) {
        // 待处理集合满了
        if (p_set_manager_->Size() > kPendingSetCapacity) {
            std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMs));
            continue;
        }

        do {
            bool bret = p_msg_buffer_->pop(p_item);
            if (bret) {
                break;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMs));
            }
        } while (b_running_);

        if (b_running_) {
            // 发送前先添加到待处理集合
            p_set_manager_->AddPending(p_item);
            // 更新最近的读offset
            p_set_manager_->UpdateLastReadOffset(p_item->ptr());

            if (p_dynamic_sp_->ClusterAvailable()) {
                // 发往Pulsar集群
                if (bPulsar) {
                    RetryThreadSendToPulsar(p_item);
                } else {  // 发往Kafka集群
                    RetryThreadSendToKafka(p_item);
                }
            } else {  // 集群当前不可用：标记失败状态
                p_set_manager_->MarkFailed(p_item);
            }
        }
    }  // 最外层的while

    Flush();
    // 退出日志
    LOG(INFO) << "RetrySendThread Exit. cluster_id=" << kClusterId;
}

void RetrySendThread::Stop() {
    b_running_ = false;
    Join();
}
////////////////////////////////////////////////////////////////////////////////

}  // namespace msg_retry
