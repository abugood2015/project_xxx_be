// Author: UserLi
#pragma once

#include <butil/logging.h>

#include "event_config_manager.h"
#include "event_counter.h"

/**
 * @brief 封装事件更新/统计的处理
 *
 */
class EventUpdateStatistics {
 public:
    /**
     * @brief Construct a new Event Update Statistics object
     *
     */
    EventUpdateStatistics() : need_send_system(false), p_event_config_manager(nullptr), p_event_counter(nullptr) {}
    void Init(bool _need_send_system, EventConfigManager* _p_event_config_manager, EventCounter* _p_event_counter) {
        need_send_system       = _need_send_system;
        p_event_config_manager = _p_event_config_manager;
        p_event_counter        = _p_event_counter;
    }

    /**
     * @brief 加载事件配置
     *
     * @return true 成功
     * @return false 失败
     */
    bool LoadEventTimerFunc() {
        if (!p_event_config_manager->Updateload()) {
            LOG(ERROR) << "reload event config failed.";
        }
        return true;
    }

    /**
     * @brief 发送事件统计
     *
     * @return true 成功
     * @return false 失败
     */
    bool MetricTimerFunc() {
        p_event_counter->sendEventMetric();
        return true;
    }

    /**
     * @brief 发送国家统计
     *
     * @return true 成功
     * @return false 失败
     */
    bool RegionTimerFunc() {
        p_event_counter->sendEventRegionMetric();
        return true;
    }

    /**
     * @brief 发送系统信息统计
     *
     * @return true 成功
     * @return false 失败
     */
    bool SystemTimerFunc() {
        if (need_send_system) {
            p_event_counter->sendSystemMetric();
        }
        return true;
    }

    /**
     * @brief 每分钟发送一次信息到kafka
     *
     * @return true
     * @return false
     */
    bool MinuterTimerFunc() {
        // 将fe统计信息发送到kafka
        p_event_counter->SendFeMetricsToKafka();
        // 将App流量统计信息发送到kafka
        p_event_counter->SendAppTrafficMetricsToKafka();
        // 将Topic多写集群缺失信息发送到kafka
        p_event_counter->SendTopicMultiClusterLossMetricsToKafka();
        return true;
    }

 private:
    bool need_send_system;  // 是否进行系统统计
    EventConfigManager* p_event_config_manager;
    EventCounter* p_event_counter;
};
