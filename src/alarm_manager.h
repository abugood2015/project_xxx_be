// Author: Larry Meng, User, User.
#pragma once

#include <butil/logging.h>
#include <string>
#include "alarm/agent_client.h"

#include "global.h"
#include "tools/my_singleton.h"
#include "wechat_robot/robot.h"

class AlarmManager {
 public:
    AlarmManager();
    ~AlarmManager() {}

    void Init(const std::string& group_id, const std::string& server_name);

    // 数据请求接受处理失败告警
    void RequestFailAlarm(int last_request, int last_fail);
    // 数据发送kafka失败告警
    void SendlogFailAlarm(const std::string& cluster_name, bool b_slaved, int last_callback, int last_fail);
    // 延迟数据发送到多维
    void ReportDelay(const std::string& cluster_name, bool b_slaved, uint64_t delay_size);

 private:
    // 接收失败数发送到多维
    void ReportFail(int last_fail, int last_succ_ratio);
    // 发送kafka失败数发送到多维
    void ReportSendKafkaFail(const std::string& cluster_name, bool b_slaved, int last_send_kafka_fail,
                             int last_send_kafka_succ_ratio);

 private:
    // 新增，上报多维监控
    bool send_metric(const char* msg);

 private:
    // SendedOffsetManager *_sended_offset_manager;

    // 用于多维监控的groupid
    std::string _group_id;
    // 服务器名，作为多维监控的维度。
    std::string _server_name;
};
