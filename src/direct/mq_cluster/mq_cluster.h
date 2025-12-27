// Author: Larry Meng/UserLi
#pragma once

#include <xxx/singleton.h>

#include <cstdint>
#include <memory>
#include <string>
#include <sstream>

#include <boost/filesystem.hpp>

#include "double_buffering/appid_name_mapping.h"

#include "mq_handler_base.h"
#include "mq_poll_thread.h"
#include "dynamic_speed_controller.h"

#include "msg_retry/msg_buffer.h"
#include "msg_retry/set_manager.h"
#include "msg_retry/retry_read_thread.h"
#include "msg_retry/retry_send_thread.h"
#include "msg_retry/retry_try_thread.h"
#include "msg_retry/sync_thread.h"

#include "global.h"
#include "tools/utils.h"
#include "tools/my_singleton.h"
#include "exception/exception_client.h"
#include "wechat_robot/robot.h"
#include "logutil/wal_manager.h"
#include "server_config.pb.h"

using std::string;

namespace mq_cluster {

/**
 * 消息队列(Kafka/Pulsar)集群的封装
 */
class MqCluster : public MqHandlerBase {
 public:
    /**
     * @brief 构造函数
     *
     * @param `cluster_id`  Kafka/Pulsar集群id
     * @param `b_pulsar`    true: Pulsar集群; false: Kafka集群.
     * @param `cluser_name` 集群名称
     * @param `cfg`         配置对象
     */
    MqCluster(int cluster_id, bool b_pulsar, const string &cluser_name, const xxx::pb3::xxxHttpBackendConf &cfg);
    // 析构
    ~MqCluster();

    /**
     * @brief 初始化
     *
     * @param `brokers`  集群
     * @param `cfg`      配置对象
     * @param `b_slaved` 是否副集群
     *
     * @returns 成功与否
     */
    bool Init(const string &brokers, const xxx::pb3::xxxHttpBackendConf &cfg, bool b_slaved);

    /**
     * @brief 启动线程运行
     */
    void Start();

    /**
     * @brief 停止线程运行
     */
    void Stop();

    /**
     * @brief 发送到本集群
     * 由MQClusterManager调用.
     *
     * @param `p_job`   异步回复的结构体智能指针
     * @param `pos`     数据项的下标
     */
    void Send(std::shared_ptr<AsyncJob> p_job, int pos);

    /**
     * @brief 判断集群类别
     *
     * @return true: pulsar集群;
     *        false: kafka集群.
     */
    bool IsPulsar() { return bPulsar; }

    /**
     * @brief 设置本对象是否可用
     */
    void SetReady(bool b_ready) { b_ready_ = b_ready; }

    /**
     * @brief 获取本对象的可用状态
     */
    bool Ready() { return b_ready_.load(); }

    /**
     * @brief 当前读写失败WAL文件间lag值。
     *
     * @return lag，单位字节。
     */
    uint64_t WRLag() { return p_wal_manager_->WRLag(); }

 public:
    /**
     * @brief 启动副集群的判断和处理
     * 由MQClusterManager启动的cubefs辅助线程定时调用.
     *
     * @param `p_slave` 副集群Cluster对象指针的引用
     *
     * @return true: 启动.
     *        false: 无操作.
     */
    bool JudgeAndStartSlaveCluster(std::shared_ptr<MqCluster> &p_slave);

    /**
     * @brief 恢复主集群的判断和处理
     * 由MQClusterManager启动的cubefs辅助线程定时调用.
     *
     * @return true: 恢复.
     *        false: 无操作.
     */
    bool JudgeAndRestoreMasterCluster();

    /**
     * @brief 停止副集群的判断和处理
     * 由MQClusterManager启动的cubefs辅助线程定时调用.
     *
     * @param `p_slave` 副集群Cluster对象指针的引用
     *
     * @return true: 启动.
     *        false: 无操作.
     */
    bool JudgeAndStopSlaveCluster(std::shared_ptr<MqCluster> &p_slave);

    /**
     * @brief 失败WAL完整的存储路径
     * 由MQClusterManager启动的cubefs辅助线程在存在lag退出时调用。
     *
     * @return path
     */
    string WalFullPath() { return final_path_; }

    /**
     * @brief lag值存盘
     * 由MQClusterManager启动的cubefs辅助线程在存在lag退出时调用。
     *
     * @param `lag` lag值
     *
     * @return path
     */
    void SaveLag(uint64_t lag);

    /**
     * @brief 进程启动时是否启动副集群Cluster对象的判断和处理
     * 由MQClusterManager启动的cubefs辅助线程在启动时调用。
     *
     * @param `p_slave` 副集群Cluster对象指针的引用
     *
     * @return true: 启动.
     *        false: 无操作.
     */
    bool JudgeStartSlaveClusterAtBoot(std::shared_ptr<MqCluster> &p_slave);

 private:
    /**
     * @brief 进程启动时是否启动副集群Cluster对象的判断实现
     *
     * @return true: 应该启动.
     *        false: 不必启动.
     */
    bool JudgeStartSlaveClusterAtBootImpl();

    /**
     * @brief 构建用于本集群最终的路径
     *
     * @param `path` 公共的路径
     *
     * @returns 最终的路径
     */
    string ConstructFinalPath(const string &path);

    /**
     * @brief 构建本集群最终路径的实现
     *
     * @param `path` 公共的路径
     *
     * @returns 最终的路径
     */
    string ConstructFinalPathImpl(const string &path);

    // 日志回调函数, 实现wal等的日志输出.
    static void LogCB(int level, const char *buf) {
        switch (level) {
            case logutil::LOG_LEVEL_TRACE:
                LOG(DEBUG) << buf;
                break;
            case logutil::LOG_LEVEL_DEBUG:
                LOG(INFO) << buf;
                break;
            case logutil::LOG_LEVEL_INFO:
                LOG(INFO) << buf;
                break;
            case logutil::LOG_LEVEL_WARN:
                LOG(WARNING) << buf;
                break;
            case logutil::LOG_LEVEL_ERROR:
                LOG(ERROR) << buf;
                break;
            case logutil::LOG_LEVEL_FATAL:
                LOG(ERROR) << buf;
                break;
        }
    }

 private:
    // 是否副集群?
    bool b_slaved_;
    // 可用状态
    std::atomic<bool> b_ready_;
    // 失败WAL文件的完整存储路径
    string final_path_;
    // 集群名称
    const string kClusterName;
    // lag值文件名
    const string kLagValueFilename;

    // WAL失败文件管理器（读写共用）
    logutil::WalManager wal_manager_;
    // WAL同步文件
    logutil::SyncFile sync_file_;
    // 数据项Buf
    msg_retry::MsgBuffer msg_buffer_;
    // 待处理集合管理器
    msg_retry::SetManager set_manager_;

    // 重传读取线程
    msg_retry::RetryReadThread retry_read_thread_;
    // 重传发送线程
    msg_retry::RetrySendThread retry_send_thread_;
    // 重传重试线程
    msg_retry::RetryTryThread retry_try_thread_;
    // WAL文件读写同步线程
    msg_retry::SyncThread sync_thread_;

    // poll线程：只用于kafka集群
    MqPollThread poll_thread_;

    // 动态速度控制线程
    DynamicSpeedController dynamic_sp_;

    // 文件号差值的告警默认值
    static const uint32_t kFileNoDeltaAlertDefaultThreshold = 5;
    // 文件号差值的告警值
    const uint32_t kFileNoDeltaAlertThreshold;

 public:
    // 本地磁盘+ cubefs 的开关，打开之后会优先读写本地磁盘，本地磁盘不足时再使用cubefs。
    static bool b_disk_cubefs_both_switch;
};

}  // namespace mq_cluster
