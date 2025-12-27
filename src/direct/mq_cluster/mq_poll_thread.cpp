// Author: Larry Meng

#include "mq_poll_thread.h"
#include "mq_handler_base.h"

namespace mq_cluster {

////////////////////////////////////////////////////////////////////////////////
MqPollThread::MqPollThread(int cluster_id, MqHandlerBase *p_normal_thread, MqHandlerBase *p_retry_send_thread,
                           MqHandlerBase *p_retry_try_thread)
    : butil::SimpleThread("MqPollThread-" + std::to_string(cluster_id))
    , b_running_(true)
    , kClusterId(cluster_id)
    , p_normal_thread_(p_normal_thread)
    , p_retry_send_thread_(p_retry_send_thread)
    , p_retry_try_thread_(p_retry_try_thread) {
    //
}

MqPollThread::~MqPollThread() {
    //
}

void MqPollThread::Run() {
    while (b_running_) {
        // 休眠
        boost::this_thread::sleep_for(boost::chrono::milliseconds(kThreadIntervalMs));

        // 定时执行
        HandleImpl();
    }

    LOG(INFO) << "MqPollThread Exit. cluster-id=" << kClusterId;
}
////////////////////////////////////////////////////////////////////////////////
void MqPollThread::HandleImpl() {
    p_normal_thread_->Poll(kPollTimeoutMs);
    p_retry_send_thread_->Poll(kPollTimeoutMs);
    p_retry_try_thread_->Poll(kPollTimeoutMs);
}

}  // namespace mq_cluster
