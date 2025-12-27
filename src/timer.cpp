// Author: UserLi

#include "timer.h"

void Timer::Init(const xxxHttpBackendConf& g_conf, EventUpdateStatistics* p_event_update_statistics) {
    conf_load_interval     = g_conf.service_conf().conf_load_interval();
    send_metric_interval   = g_conf.service_conf().send_metric_interval();
    region_report_interval = g_conf.service_conf().region_report_interval();
    system_report_interval = g_conf.service_conf().system_report_interval();

    req_stat_timer.Init(&req_stat_obj);
    load_event_timer.Init(p_event_update_statistics);
    event_metric_timer.Init(p_event_update_statistics);
    event_region_timer.Init(p_event_update_statistics);
    event_system_timer.Init(p_event_update_statistics);
    minute_timer.Init(p_event_update_statistics);
}

void Timer::Start() {
    req_stat_timer.Start(60 * 1000);
    load_event_timer.Start(conf_load_interval * 1000);
    event_metric_timer.Start(send_metric_interval * 1000);
    event_region_timer.Start(region_report_interval * 1000);
    event_system_timer.Start(system_report_interval * 1000);
    minute_timer.Start(minute_interval * 1000);
}

void Timer::Stop() {
    req_stat_timer.Stop();
    load_event_timer.Stop();
    event_metric_timer.Stop();
    event_region_timer.Stop();
    event_system_timer.Stop();
    minute_timer.Stop();
}
