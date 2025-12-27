// Author: LarryMeng, User, User, User.
#pragma once

#include <gflags/gflags.h>
#include <stdio.h>

#include <butil/logging.h>
#include <xxx/singleton.h>
#include <xxx/alarm/agent_client.h>

#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include <string>

#include "cache/async_msg_cache.h"
#include "tools/utils.h"

// 多维
#define HTTP_FRONTEND_METRIC_NAME "xxx.xxx_pb_fe_in_yy_server"
#define HTTP_FRONTEND_DELAY_TAG "wal_lag_mb"
#define HTTP_FRONTEND_FAIL_TAG "last_fail"
#define HTTP_FRONTEND_SUCC_RATIO_TAG "last_succ_ratio"

// 最多重试次数
#define MAX_TRY_NUM 3

/**
 * 告警管理器
 */
class PbAlarmManager {
 public:
    PbAlarmManager() {}
    ~PbAlarmManager() {}

    /**
     * @brief 上报delay至多维监控
     * 由 DynamicSpeedManager 调用.
     *
     * @returns 成功与否
     */
    bool ReportDelay();

    /**
     * @brief 上报 请求be失败次数与成功率 至多维监控
     * 由 DynamicSpeedManager 调用.
     *
     * @param `last_send` 最近1分钟内请求be的总次数(即：成功+失败)
     * @param `last_fail` 最近1分钟内请求be的失败次数
     */
    void RequestBe(int last_send, int last_fail);

 private:
    /**
     * @brief 将统计信息发送到本机上的代理服务
     *
     * @param `p_agent_client` 代理客户端
     * @param `sz_metrics_msg` 统计信息
     *
     * @returns 成功与否
     */
    bool SendMetricsComm(opdev::AgentClient *p_agent_client, const char *sz_metrics_msg) {
        int try_num = 1;
        while (try_num <= MAX_TRY_NUM) {
            if (!p_agent_client->send_metrics(sz_metrics_msg)) {
                LOG(ERROR) << "send metric failed, retry= " << try_num;
                try_num += 1;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            } else {
                return true;
            }
        }
        return false;
    }
};

