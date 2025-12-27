// Author: LarryMeng/UserLi

#include "cubefs_assistant_thread.h"

namespace mq_cluster {

CubefsAssistantThread::CubefsAssistantThread()
    : butil::SimpleThread("CubefsAssistantThread"), b_running_(true), check_interval_(kDefaultInterval) {}

CubefsAssistantThread::~CubefsAssistantThread() {}

void CubefsAssistantThread::Run() {
    LOG(INFO) << "CubefsAssistantThread start.";

    bool b_first = true;
    while (b_running_) {
        // 遍历每个集群
        for (auto &iter : *p_master_cluster_dict_) {
            const int kClusterId                 = iter.first;
            std::shared_ptr<MqCluster> &p_master = iter.second;
            // 必须使用引用，否则还是为空指针！
            std::shared_ptr<MqCluster> &p_slaved = (*p_slaved_cluster_dict_)[kClusterId];

            // 首次判断副集群Cluster对象是否创建与启动
            if (b_first) {
                p_master->JudgeStartSlaveClusterAtBoot(p_slaved);
            }

            // 启动副集群的判断和处理
            p_master->JudgeAndStartSlaveCluster(p_slaved);
            // 恢复主集群的判断和处理
            p_master->JudgeAndRestoreMasterCluster();
            // 停止副集群的判断和处理
            p_master->JudgeAndStopSlaveCluster(p_slaved);

            if (!b_running_) {
                break;
            }
        }
        b_first = false;

        // 休眠(可随时中断)
        {
            std::unique_lock<std::mutex> lk(cv_m_);
            cv_.wait_for(lk, std::chrono::seconds(check_interval_));
            if (!b_running_) {
                break;
            }
        }
    }

    // 进程退出后，如果副集群Cluster对象有lag，需要告警出来。
    // fixed @2025/04/09: 存储到磁盘，方便下次启动时判断是否要启动副集群Cluster对象。
    for (auto &iter : *p_master_cluster_dict_) {
        const int kClusterId                = iter.first;
        std::shared_ptr<MqCluster> p_master = iter.second;
        std::shared_ptr<MqCluster> p_slaved = (*p_slaved_cluster_dict_)[kClusterId];
        uint64_t lag                        = 0;
        if (p_slaved) {
            lag = p_slaved->WRLag();
            if (lag > 0) {
                char lagbuf[160];
                snprintf(lagbuf, sizeof(lagbuf), "cluster_id=%d lag=%luB(%s) wal_fullpath=%s", kClusterId, lag,
                         Utils::HumanSize(lag).c_str(), p_slaved->WalFullPath().c_str());
                LOG(INFO) << "slave-cluster exit but still has lag: " << lagbuf;
                MySingleton<WechatQunRobot>::instance().SendImportantAlarm("SlaveClusterExitLag", lagbuf);
            }
        }
        // lag值存盘处理
        p_master->SaveLag(lag);
    }

    // 退出日志
    LOG(INFO) << "CubefsAssistantThread exit.";
}

void CubefsAssistantThread::Stop() {
    // 跳出循环
    b_running_ = false;

    // 中断休眠
    cv_.notify_one();

    // 等待线程退出
    Join();
}
////////////////////////////////////////////////////////////////////////////////

}  // namespace mq_cluster
