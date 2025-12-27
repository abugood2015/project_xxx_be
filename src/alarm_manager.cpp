// Author: Larry Meng, User, User.

#include "alarm_manager.h"
#include <gflags/gflags.h>
#include <stdio.h>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT
#include "../tools/utility.h"

DEFINE_bool(alarm_manager_turn_off, false, "alarm_manager_turn_off");
#define HTTP_BACKEND_METRIC_NAME "xxx.xxx_http_backend"
#define HTTP_BACKEND_DELAY_TAG "wal_lag_mb"
#define HTTP_BACKEND_FAIL_TAG "last_fail"
#define HTTP_BACKEND_SUCC_RATIO_TAG "last_succ_ratio"
#define HTTP_BACKEND_SEND_KAFKA_FAIL_TAG "last_send_kafka_fail"
#define HTTP_BACKEND_SEND_KAFKA_SUCC_RATIO_TAG "last_send_kafka_succ_ratio"

AlarmManager::AlarmManager() {}

void AlarmManager::Init(const std::string& group_id, const std::string& server_name) {
    _group_id    = group_id;
    _server_name = server_name;
}

void AlarmManager::RequestFailAlarm(int last_request, int last_fail) {
    if (last_request <= 0 || last_fail <= 0) return;
    int last_succ_ratio = (last_request - last_fail) * 100.0 / last_request;
    // 失败数达到阀值或者失败率达到阀值则告警
    ReportFail(last_fail, last_succ_ratio);
}

void AlarmManager::SendlogFailAlarm(const std::string& cluster_name, bool b_slaved, int last_callback, int last_fail) {
    if (last_callback <= 0 || last_fail <= 0) return;
    int last_send_kafka_succ_ratio = (last_callback - last_fail) * 100.0 / last_callback;
    // 失败数达到阀值或者失败率达到阀值则告警
    ReportSendKafkaFail(cluster_name, b_slaved, last_fail, last_send_kafka_succ_ratio);
}

void AlarmManager::ReportDelay(const std::string& cluster_name, bool b_slaved, uint64_t delay_size) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint64_t ms = tv.tv_sec * 1000 + tv.tv_usec / 1000;

    std::string self_ip = getlocalip();

    ostringstream os;
    os << "{"
       << "\"name\":\"" << HTTP_BACKEND_METRIC_NAME << "\", \"server_name\":\"" << _server_name
       << "\", \"value\":" << delay_size / 1024 / 1024 << ", \"timestamp\":" << ms << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"group\":\"" << _group_id << "\", \"metric_name\":\""
       << HTTP_BACKEND_DELAY_TAG << "\", \"cluster\":\"" << cluster_name << "\", \"slaved\":" << (b_slaved ? 1 : 0)
       << "}}";

    send_metric(os.str().c_str());
}
////////////////////////////////////////////////////////////////////////////////
void AlarmManager::ReportFail(int last_fail, int last_succ_ratio) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint64_t ms = tv.tv_sec * 1000 + tv.tv_usec / 1000;

    std::string self_ip = getlocalip();

    ostringstream os;
    os << "{"
       << "\"name\":\"" << HTTP_BACKEND_METRIC_NAME << "\", \"server_name\":\"" << _server_name
       << "\", \"value\":" << last_fail << ", \"timestamp\":" << ms << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"group\":\"" << _group_id << "\", \"metric_name\":\""
       << HTTP_BACKEND_FAIL_TAG << "\", \"cluster\":\"\"}}";

    send_metric(os.str().c_str());

    os.str("");
    os.clear();
    os << "{"
       << "\"name\":\"" << HTTP_BACKEND_METRIC_NAME << "\", \"server_name\":\"" << _server_name
       << "\", \"value\":" << last_succ_ratio << ", \"timestamp\":" << ms << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"group\":\"" << _group_id << "\", \"metric_name\":\""
       << HTTP_BACKEND_SUCC_RATIO_TAG << "\",\"cluster\":\"\"}}";

    send_metric(os.str().c_str());
}

void AlarmManager::ReportSendKafkaFail(const std::string& cluster_name, bool b_slaved, int last_send_kafka_fail,
                                       int last_send_kafka_succ_ratio) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint64_t ms = tv.tv_sec * 1000 + tv.tv_usec / 1000;

    std::string self_ip = getlocalip();

    ostringstream os;
    os << "{"
       << "\"name\":\"" << HTTP_BACKEND_METRIC_NAME << "\", \"server_name\":\"" << _server_name
       << "\", \"value\":" << last_send_kafka_fail << ", \"timestamp\":" << ms << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"group\":\"" << _group_id << "\", \"metric_name\":\""
       << HTTP_BACKEND_SEND_KAFKA_FAIL_TAG << "\", \"cluster\":\"" << cluster_name
       << "\", \"slaved\":" << (b_slaved ? 1 : 0) << "}}";

    send_metric(os.str().c_str());

    os.str("");
    os.clear();
    os << "{"
       << "\"name\":\"" << HTTP_BACKEND_METRIC_NAME << "\", \"server_name\":\"" << _server_name
       << "\", \"value\":" << last_send_kafka_succ_ratio << ", \"timestamp\":" << ms << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"group\":\"" << _group_id << "\", \"metric_name\":\""
       << HTTP_BACKEND_SEND_KAFKA_SUCC_RATIO_TAG << "\", \"cluster\":\"" << cluster_name
       << "\", \"slaved\":" << (b_slaved ? 1 : 0) << "}}";

    send_metric(os.str().c_str());
}
////////////////////////////////////////////////////////////////////////////////////////////////////

// 调用本地agent接口发送数据至多维监控
bool AlarmManager::send_metric(const char* msg) {
    // added @2023/03/20 by meng: 在测试环境下不发送告警
    if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
        return true;
    }

    opdev::AgentClient agent_client;
    if (FLAGS_alarm_manager_turn_off) {
        LOG(INFO) << msg;
        return true;
    }
    if (!agent_client.init_socket()) {
        LOG(ERROR) << "send metrics failed, init socket error: " << msg;
        MySingleton<WechatQunRobot>::instance().SendImportantAlarm("AlarmManager", "agent_client init_socket failed!");
        return false;
    }
    // xxx_DATA_COLLECT_FID为xxx数据接收监控ID，sid为策略ID，可在监控平台配置
    int try_num = 1;
    while (try_num <= 3) {
        if (!agent_client.send_metrics(msg)) {
            LOG(ERROR) << "try=" << try_num << " send metrics failed: " << msg;
            try_num += 1;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        return true;
    }
    MySingleton<WechatQunRobot>::instance().SendImportantAlarm("AlarmManager", msg);
    return false;
}
