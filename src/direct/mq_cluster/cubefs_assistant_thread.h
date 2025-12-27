// Author: LarryMeng/UserLi
#pragma once

#include <butil/logging.h>
#include <butil/threading/simple_thread.h>

#include <memory>
#include <string>
#include <chrono>              // NOLINT
#include <thread>              // NOLINT
#include <condition_variable>  // NOLINT
#include <vector>
#include <unordered_map>

#include "mq_cluster.h"
#include "tools/utils.h"
#include "tools/my_singleton.h"
#include "wechat_robot/robot.h"

namespace mq_cluster {

/**
 * cubefs辅助线程
 * 主副集群Cluster对象的处理，由MQClusterManager调用。
 *
 * 具体的设计：
 * http://wiki.xxx.com:8080/pages/viewpage.action?pageId=1124434361#id-%E5%A4%B1%E8%B4%A5%E9%87%8D%E4%BC%A0%E7%B3%BB%E7%BB%9F-6.3.3%E5%89%AF%E9%9B%86%E7%BE%A4%E6%A8%A1%E5%BC%8F
 */
class CubefsAssistantThread : public butil::SimpleThread {
 public:
    /**
     * @brief 构造函数
     */
    CubefsAssistantThread();
    // 析构
    ~CubefsAssistantThread();

    /**
     * @brief 初始化
     *
     * @param `check_interval`        定期检查的时间间隔
     * @param `p_master_cluster_dict` 主集群Cluster对象指针的字典指针
     * @param `p_slaved_cluster_dict` 副集群Cluster对象指针的字典指针
     */
    void Init(int check_interval, std::unordered_map<int, std::shared_ptr<MqCluster>>* p_master_cluster_dict,
              std::unordered_map<int, std::shared_ptr<MqCluster>>* p_slaved_cluster_dict) {
        if (0 < check_interval) {
            check_interval_ = check_interval;
        }
        p_master_cluster_dict_ = p_master_cluster_dict;
        p_slaved_cluster_dict_ = p_slaved_cluster_dict;
    }

    /**
     * @brief 线程运行函数
     */
    virtual void Run();

    /**
     * @brief 停止线程运行
     */
    void Stop();

 private:
    bool b_running_;

    // 条件变量, 用于可随时唤醒的休眠.
    std::condition_variable cv_;
    std::mutex cv_m_;

    // 主集群Cluster对象指针的字典指针，外部传入。
    std::unordered_map<int, std::shared_ptr<MqCluster>>* p_master_cluster_dict_;
    // 副集群Cluster对象指针的字典指针，外部传入。
    std::unordered_map<int, std::shared_ptr<MqCluster>>* p_slaved_cluster_dict_;

    // 线程定时检查的默认时间间隔，单位秒。
    static const int kDefaultInterval = 10;
    // 线程定时检查的时间间隔，单位秒。
    int check_interval_;
};

}  // namespace mq_cluster
