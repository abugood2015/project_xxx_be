// Author: UserLi
#pragma once

#include <xxx/singleton.h>
#include <xxx/util/timer_task.h>
#include <butil/logging.h>

#include "alarm_manager.h"
#include "bvar_request_recorder.h"
#include "server_config.pb.h"
#include "event_update_statistics.h"

/**
 * @brief 请求统计
 *
 */
class RequestStatistics {
 public:
    /**
     * @brief 定时打印统计日志
     *
     */
    bool TimerFunc() {
        int succ  = ::xxx::Singleton<BvarRequestRecorder>::get()->GetRequestSuccLastMin();
        int fail  = ::xxx::Singleton<BvarRequestRecorder>::get()->GetRequestFailLastMin();
        int total = succ + fail;
        LOG(INFO) << "last minute deal totalcount:" << total << ", success:" << succ << ", fail:" << fail;

        // 添加数据处理失败率告警
        ::xxx::Singleton<AlarmManager>::get()->RequestFailAlarm(total, fail);
        return true;
    }
};

/**
 * @brief 定时器
 *
 */
class Timer {
 public:
    Timer()
        : conf_load_interval(60)
        , send_metric_interval(60)
        , region_report_interval(60)
        , system_report_interval(60)
        , minute_interval(60) {}
    void Init(const xxxHttpBackendConf& g_conf, EventUpdateStatistics* p_event_update_statistics);
    void Start();
    void Stop();

 private:
    RequestStatistics req_stat_obj;
    xxx::TimerTask<RequestStatistics, &RequestStatistics::TimerFunc> req_stat_timer;

    xxx::TimerTask<EventUpdateStatistics, &EventUpdateStatistics::LoadEventTimerFunc> load_event_timer;
    xxx::TimerTask<EventUpdateStatistics, &EventUpdateStatistics::MetricTimerFunc> event_metric_timer;
    xxx::TimerTask<EventUpdateStatistics, &EventUpdateStatistics::RegionTimerFunc> event_region_timer;
    xxx::TimerTask<EventUpdateStatistics, &EventUpdateStatistics::SystemTimerFunc> event_system_timer;
    xxx::TimerTask<EventUpdateStatistics, &EventUpdateStatistics::MinuterTimerFunc> minute_timer;

 private:
    int conf_load_interval;
    int send_metric_interval;
    int region_report_interval;
    int system_report_interval;
    int minute_interval;
};
