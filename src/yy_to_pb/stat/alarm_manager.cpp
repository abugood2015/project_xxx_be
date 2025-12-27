// Author: LarryMeng, User, User, User.

#include "alarm_manager.h"

DEFINE_bool(pb_alarm_manager_turn_off, false, "pb_alarm_manager_turn_off");

bool PbAlarmManager::ReportDelay() {
    uint64_t delay_size = xxx::Singleton<AsyncMsgCache>::get()->GetCacheFilesSize();

    opdev::AgentClient agent_client;
    if (FLAGS_pb_alarm_manager_turn_off) {
        LOG(INFO) << "ReportDelay CacheFilesSize=" << Utils::HumanSize(delay_size);
        return true;
    }
    if (!agent_client.init_socket()) {
        LOG(ERROR) << "send alarm failed, init socket error. CacheFilesSize=" << Utils::HumanSize(delay_size);
        return false;
    }

    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint64_t ms = tv.tv_sec * 1000 + tv.tv_usec / 1000;

    std::string self_ip = Utils::LocalIp();

    std::ostringstream os;
    os << "{"
       << "\"name\":\"" << HTTP_FRONTEND_METRIC_NAME << "\", \"value\":" << delay_size << ", \"timestamp\":" << ms
       << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"metric_name\":\"" << HTTP_FRONTEND_DELAY_TAG << "\"}}";

    return SendMetricsComm(&agent_client, os.str().c_str());
}

void PbAlarmManager::RequestBe(int last_send, int last_fail) {
    // 避免分母为0
    if (last_send <= 0 || last_fail <= 0) return;
    // 成功率
    int last_succ_ratio = (last_send - last_fail) * 100.0 / last_send;

    opdev::AgentClient agent_client;
    if (FLAGS_pb_alarm_manager_turn_off) {
        LOG(INFO) << "RequestBe: last_fail=" << last_fail << " last_succ_ratio=" << last_succ_ratio;
        return;
    }
    if (!agent_client.init_socket()) {
        LOG(ERROR) << "send alarm failed, init socket error. last_fail=" << last_fail
                   << " last_succ_ratio=" << last_succ_ratio;
        return;
    }

    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint64_t ms = tv.tv_sec * 1000 + tv.tv_usec / 1000;

    std::string self_ip = Utils::LocalIp();
    std::ostringstream os;
    os << "{"
       << "\"name\":\"" << HTTP_FRONTEND_METRIC_NAME << "\", \"value\":" << last_fail << ", \"timestamp\":" << ms
       << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"metric_name\":\"" << HTTP_FRONTEND_FAIL_TAG << "\"}}";
    SendMetricsComm(&agent_client, os.str().c_str());

    os.str("");
    os.clear();
    os << "{"
       << "\"name\":\"" << HTTP_FRONTEND_METRIC_NAME << "\", \"value\":" << last_succ_ratio << ", \"timestamp\":" << ms
       << ", \"tags\":{"
       << "\"host\":\"" << self_ip << "\", \"metric_name\":\"" << HTTP_FRONTEND_SUCC_RATIO_TAG << "\"}}";
    SendMetricsComm(&agent_client, os.str().c_str());
}

