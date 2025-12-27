// Author: Meng

#include "thread_base.h"

void ThreadBase::Run() {
    // 延迟
    std::this_thread::sleep_for(std::chrono::microseconds(delay_));

    // 首次执行
    HandleImpl(true);

    while (b_running_) {
        // 休眠(可随时中断)
        {
            std::unique_lock<std::mutex> lk(cv_m_);
            cv_.wait_for(lk, std::chrono::milliseconds(interval_));
            if (!b_running_) {
                break;
            }
        }

        // 定时执行
        HandleImpl(false);
    }

    LOG(INFO) << name_ << " Exit.";
}

void ThreadBase::Stop() {
    // 跳出循环
    b_running_ = false;

    // 中断休眠
    cv_.notify_one();

    // 等待线程退出
    Join();
}
