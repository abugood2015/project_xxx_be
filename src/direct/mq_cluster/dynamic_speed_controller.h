// Author: Larry Meng/UserLi
#pragma once

#include <xxx/singleton.h>
#include <butil/logging.h>
#include <butil/threading/simple_thread.h>
#include <butil/time.h>
#include <bvar/bvar.h>

#include <string>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "alarm_manager.h"
#include "logutil/wal_manager.h"
#include "tools/utils.h"
#include "server_config.pb.h"

using std::string;

namespace mq_cluster {

/**
 * 动态速度控制线程.
 *
 * 用途：动态实时地计算每个集群的发送成功率。
 */
class DynamicSpeedController : public butil::SimpleThread {
 public:
    DynamicSpeedController(int cluster_id, int interval, const string &cluster_name);

    /**
     * @brief 初始化
     *
     * @param `cfg`      配置对象
     * @param `b_slaved` 是否副集群
     *
     * @returns 成功与否
     */
    bool Init(const xxx::pb3::xxxHttpBackendConf &cfg, bool b_slaved, logutil::WalManager *p_wal_manager);

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop() { b_running_ = false; }

    void AddSendFail() { send_fail_count_ << 1; }
    void AddSendSucc() { send_succ_count_ << 1; }

    /**
     * @brief 集群当前状态
     *
     * @returns true: 可用.
     *         false: 不可用.
     */
    bool ClusterAvailable() { return b_available_.load(); }

 private:
    bool Expose(const string &prefix);

    /**
     * @brief 具体的处理逻辑
     */
    void HandleImpl();

    /**
     * @brief 上报到多维
     */
    void Report();

 private:
    bool b_running_;
    bool b_slaved_;  // 是否副集群
    const int kClusterId;
    const string kClusterName;                  // 集群名称
    const int kIntervalSec;                     // 集群状态统计时间窗口
    static const int kDefaultIntervalSec = 3;   // 集群状态默认的统计时间窗口
    const int kReportInterval            = 60;  // 上报多维的时间间隔，单位秒。

    // 线程的休眠时间, 单位毫秒.
    static const int kThreadIntervalMs = 50;
    int64_t last_invoke_ms_;
    int64_t last_report_sec_;
    int ratio_threshold_;
    std::atomic<bool> b_available_;  // 集群当前可用状态

    bvar::Adder<uint64_t> send_fail_count_;
    bvar::Adder<uint64_t> send_succ_count_;
    bvar::Window<bvar::Adder<uint64_t>> send_fail_qpm_;
    bvar::Window<bvar::Adder<uint64_t>> send_succ_qpm_;

    // WAL失败文件管理器指针，由外部初始化时传入。
    logutil::WalManager *p_wal_manager_;
};
}  // namespace mq_cluster
