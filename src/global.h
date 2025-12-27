// Author: Meng
#pragma once

#include <signal.h>
#include <setjmp.h>

#include <string>
#include <unordered_map>
#include <unordered_set>

#include "server_config.pb.h"

extern int g_signo;
extern volatile sig_atomic_t g_canjmp;
extern sigjmp_buf g_jmpBuf;

using std::string;

/**
 * yy事件字段类型的枚举
 */
enum ColumnType {
    Column_Type_Uint8_t,
    Column_Type_Uint16_t,
    Column_Type_Uint32_t,
    Column_Type_Uint64_t,
    Column_Type_Double,
    Column_Type_String,
    Column_Type_Vector_String,
    Column_Type_Map_String_String,
    Column_Type_Vector_Struct,
    Column_Type_Unkown
};

namespace global {

/**
 * 全局单例.
 */
class Global {
 public:
    /**
     * @brief 默认构造函数
     */
    Global() : speed_control_interval_second(3) {}

    /**
     * @brief 初始化
     *
     * @param `conf` 配置
     */
    void Init(const xxx::pb3::xxxHttpBackendConf &conf) {
        conf_    = conf;
        wx_conf_ = conf.wechat_qun_robot_conf();

        // added @2023/10/27 by meng: 获取配置的复用事件信息
        for (int idx = 0; idx < conf.multiplex_events_size(); ++idx) {
            uint32_t uri               = conf.multiplex_events(idx).uri();
            multiplex_event_dict_[uri] = conf.multiplex_events(idx);
        }
    }

 public:
    /**
     * @brief 获取进程配置
     *
     * @returns 配置对象
     */
    xxx::pb3::xxxHttpBackendConf Conf() { return conf_; }

    /**
     * @brief 获取微信群告警机器人配置
     *
     * @returns 配置对象
     */
    xxx::pb3::WechatQunRobotConf WechatQunRobotConf() { return wx_conf_; }

    /**
     * @brief xxxLive虚假用户加载数据表时的时间片段
     *
     * @returns 时间片段, 单位秒.
     */
    int xxxLiveFakerLoadTsFragment() {
        uint32_t ts_fragment = wx_conf_.faker_load_ts_fragment();
        if (0 == ts_fragment) {
            return 60;
        }
        return ts_fragment;
    }

    /**
     * @brief xxxLive虚假用户开关
     *
     * @returns True: 打开;
     *         False: 关闭.
     */
    bool xxxLiveFakerSwitch() { return wx_conf_.faker_switch(); }

 public:
    /**
     * @brief 测试环境
     *
     * @returns env对象
     */
    xxx::pb3::DebugEnv DebugEnv() { return conf_.debug_env(); }

    /**
     * @brief 联调模式的开关
     *
     * @returns True: 打开;
     *         False: 关闭.
     */
    // bool JointDebuggingSwitch() { return conf_.joint_debugging_switch(); }

    /**
     * @brief 测试环境的开关
     *
     * @returns True: 打开;
     *         False: 关闭.
     */
    bool DebugEnvSwitch() { return conf_.debug_env().d_switch(); }

    /**
     * @brief 测试环境下的单个日志文件大小
     *
     * @returns size
     */
    uint32_t DebugEnvLogFileMaxSize() { return conf_.debug_env().log_file_max_size(); }

    /**
     * @brief 测试环境下的日志文件截断的阈值大小
     *
     * @returns size
     */
    uint64_t DebugEnvLogFileTruncateThreshold() {
        return conf_.debug_env().log_file_max_size() * conf_.debug_env().log_file_truncate_threshold();
    }

    /**
     * @brief 测试环境下的当队列空时休眠的毫秒数
     *
     * @returns 单位毫秒
     */
    uint32_t DebugEnvSleepMsWhenQueueEmpty() { return conf_.debug_env().sleep_ms_when_queue_empty(); }

    /**
     * @brief 测试环境下的刷新到磁盘文件的时间间隔
     *
     * @returns 单位毫秒
     */
    uint32_t DebugEnvFlushInterval() { return conf_.debug_env().flush_interval(); }

    /**
     * @brief 测试环境下的idle时间的阈值
     *
     * @returns 单位毫秒
     */
    uint32_t DebugEnvIdleThreshold() { return conf_.debug_env().idle_threshold(); }

 public:
    /**
     * @brief 消息队列集群id集合添加id, 单线程初始化时调用
     *
     * @param cluster_id 消息队列集群id
     */
    void AddCluster(uint32_t cluster_id) { clusters.insert(cluster_id); }

    /**
     * @brief 判断消息队列集群是否存在, 多线程并发读, 不需要加锁
     *
     * @param cluster_id 消息队列集群id
     * @return true 存在, false 不存在
     */
    bool ClusterExist(uint32_t cluster_id) { return clusters.count(cluster_id); }

    /**
     * @brief 判断消息队列集群是否存在
     *
     * @param `set` 集群的集合
     *
     * @return true: 都存在
     *        false: 至少有一个不存在
     */
    bool ClusterExist(const std::unordered_set<uint32_t> &set) {
        for (const auto &cid : set) {
            if (clusters.end() == clusters.find(cid)) {
                return false;
            }
        }
        return true;
    }

    int SpeedControlIntervalSecond() { return speed_control_interval_second; }

 public:
    /**
     * @brief 复用事件的获取
     *
     * @param `uri`     目标事件uri
     * @param `p_event` 保存事件信息
     *
     * @return true 存在, false 不存在
     */
    bool GetMultiplexEvent(uint32_t uri, xxx::pb3::MultiplexEvent *p_event) {
        auto search = multiplex_event_dict_.find(uri);
        if (multiplex_event_dict_.end() != search) {
            p_event->CopyFrom(search->second);
            return true;
        }
        return false;
    }

 public:
    // 联调的标志, 方便查看日志.
    static const char *kJointDebuggingFlag;

    // 回复上游的错误码
    static const int kRespErrOfMqDisk = 101;  // mq和cubefs同时失败

 private:
    // 完整的配置
    xxx::pb3::xxxHttpBackendConf conf_;
    // 微信群告警机器人配置
    xxx::pb3::WechatQunRobotConf wx_conf_;
    // 消息队列集群id集合
    std::set<uint32_t> clusters;
    // 发送速度控制间隔
    const int speed_control_interval_second;

    // added @2023/10/27: 复用uri字典.
    // key  : uri
    // value: xxx::pb3::MultiplexEvent
    std::unordered_map<uint32_t, xxx::pb3::MultiplexEvent> multiplex_event_dict_;
};

}  // namespace global
