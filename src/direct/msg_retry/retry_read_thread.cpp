// Author: LarryMeng/UserLi

#include "retry_read_thread.h"

namespace msg_retry {

RetryReadThread::RetryReadThread(int cluster_id)
    : butil::SimpleThread("RetryReadThread-" + std::to_string(cluster_id))
    , kClusterId(cluster_id)
    , b_running_(true)
    , p_kafka_client_(nullptr) {
    //
}

RetryReadThread::~RetryReadThread() {
    //
}

void RetryReadThread::Init(MsgBuffer* p_msg_buffer, logutil::WalManager* p_wal_manager) {
    p_msg_buffer_  = p_msg_buffer;
    p_wal_manager_ = p_wal_manager;
}

void RetryReadThread::Run() {
    bool reuse                                      = false;
    std::shared_ptr<xxx::logutil::WalItem> p_item = nullptr;

    while (b_running_) {
        if (p_kafka_client_) {
            // 非阻塞刷新librdkafka内部缓存，尽早触发回调。
            p_kafka_client_->Poll(0);
        }

        if (!reuse) {
            p_item = std::make_shared<xxx::logutil::WalItem>();
        }

        if (p_wal_manager_->Next(p_item.get())) {
            reuse = false;
            do {
                bool bret = p_msg_buffer_->push(p_item);
                if (bret) {
                    break;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMs));
                }
            } while (b_running_);
        } else {
            reuse = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMs));
        }
    }  // 最外层的while

    // 退出日志
    LOG(INFO) << "RetryReaadThread Exit. cluster_id=" << kClusterId;
}

void RetryReadThread::Stop() {
    b_running_ = false;
    Join();
}
////////////////////////////////////////////////////////////////////////////////

}  // namespace msg_retry
