// Author: Larry Meng/UserLi

#include "dynamic_speed_controller.h"
#include <string>

namespace mq_cluster {

DynamicSpeedController::DynamicSpeedController(int cluster_id, int interval, const string &cluster_name)
    : butil::SimpleThread("DynamicSpeedController-" + std::to_string(cluster_id))
    , b_running_(true)
    , b_slaved_(false)
    , kClusterId(cluster_id)
    , kClusterName(cluster_name)
    , kIntervalSec(interval > 0 ? interval : kDefaultIntervalSec)
    , send_fail_qpm_(&send_fail_count_, kIntervalSec)
    , send_succ_qpm_(&send_succ_count_, kIntervalSec)
    , last_invoke_ms_(butil::gettimeofday_ms())
    , last_report_sec_(butil::gettimeofday_s())
    , ratio_threshold_(30) {
    b_available_ = true;
}

bool DynamicSpeedController::Init(const xxx::pb3::xxxHttpBackendConf &cfg, bool b_slaved,
                                  logutil::WalManager *p_wal_manager) {
    b_slaved_      = b_slaved;
    p_wal_manager_ = p_wal_manager;
    bool bret =
        Expose("DynamicSpeedController-" + string(b_slaved ? "slaved-" : "master-") + std::to_string(kClusterId) + "-");
    if (!bret) {
        return false;
    }

    if (0 != cfg.direct_conf().cluster_unavailable_succ_ratio_threshold()) {
        ratio_threshold_ = cfg.direct_conf().cluster_unavailable_succ_ratio_threshold();
    }

    return true;
}

bool DynamicSpeedController::Expose(const string &prefix) {
    if (0 != send_fail_count_.expose(prefix + "send_fail_count")) return false;
    if (0 != send_succ_count_.expose(prefix + "send_succ_count")) return false;
    if (0 != send_fail_qpm_.expose(prefix + "send_fail_qpm")) return false;
    if (0 != send_succ_qpm_.expose(prefix + "send_succ_qpm")) return false;

    return true;
}

void DynamicSpeedController::Run() {
    while (b_running_) {
        // 休眠
        boost::this_thread::sleep_for(boost::chrono::milliseconds(kThreadIntervalMs));

        // 定时执行
        HandleImpl();
    }

    LOG(INFO) << "DynamicSpeedController Exit. cluster-id=" << kClusterId;
}

void DynamicSpeedController::HandleImpl() {
    // 上报到多维
    Report();

    int64_t det = butil::gettimeofday_ms() - last_invoke_ms_;
    if (det < kIntervalSec * 1000) {
        return;
    }
    last_invoke_ms_ = butil::gettimeofday_ms();

    uint64_t last_fail  = send_fail_qpm_.get_value();
    uint64_t last_succ  = send_succ_qpm_.get_value();
    uint64_t last_total = last_fail + last_succ;
    LOG(DEBUG) << "cluster-id=" << kClusterId << " lfail=" << last_fail << " lsucc=" << last_succ
               << " ltotal=" << last_total;
    if (last_total > 0) {
        double ratio = (last_succ * 100) / (last_total + .0);
        if (ratio < ratio_threshold_) {
            b_available_ = false;
            LOG(INFO) << "cluster-id=" << kClusterId << " unavailable! ratio=" << ratio;
        } else {
            b_available_ = true;
        }
    }
}

void DynamicSpeedController::Report() {
    int64_t det = butil::gettimeofday_s() - last_report_sec_;
    if (det < kReportInterval) {
        return;
    }
    last_report_sec_ = butil::gettimeofday_s();

    // 将mq集群的成功率发送到多维
    {
        uint64_t last_fail  = send_fail_qpm_.get_value();
        uint64_t last_succ  = send_succ_qpm_.get_value();
        uint64_t last_total = last_fail + last_succ;

        if (last_total > 0) {
            xxx::Singleton<AlarmManager>::get()->SendlogFailAlarm(kClusterName, b_slaved_, last_total, last_fail);
            char sz_ratio[32];
            snprintf(sz_ratio, sizeof(sz_ratio), "%.2f", (last_succ * 100.0) / last_total);
            LOG(INFO) << "cluster_id=" << kClusterId << "(" << kClusterName
                      << ") slaved=" << (b_slaved_ ? "true" : "false") << " mq-succ-ratio=" << sz_ratio;
        }
    }

    // 将mq集群的lag发送到多维
    {
        uint64_t lag = p_wal_manager_->WRLag();
        if (lag > 0) {
            xxx::Singleton<AlarmManager>::get()->ReportDelay(kClusterName, b_slaved_, lag);
        }
        LOG(INFO) << "cluster_id=" << kClusterId << "(" << kClusterName << ") slaved=" << (b_slaved_ ? "true" : "false")
                  << " lag=" << Utils::HumanSize(lag);
    }
}

}  // namespace mq_cluster
