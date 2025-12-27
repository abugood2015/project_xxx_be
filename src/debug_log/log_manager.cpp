// Author: Meng

#include "log_manager.h"

namespace debug_log {

int LogManager::Init(const xxx::pb3::DebugEnv &conf) {
    conf_ = conf;

    thread_num_ = conf.debug_thread_num();
    if (0 == thread_num_) {
        // CPU核心个数
        thread_num_ = boost::thread::hardware_concurrency();
        LOG(INFO) << "debug_thread_num: " << conf.debug_thread_num() << " => " << thread_num_;
    }
    if (0 == thread_num_) {
        thread_num_ = 1;
        LOG(INFO) << "debug_thread_num: 0 ==> " << thread_num_;
    }

    return 0;
}
////////////////////////////////////////////////////////////////////////////////
void LogManager::Start() {
    for (uint32_t idx = 0; idx < thread_num_; ++idx) {
        thread_group_.push_back(std::make_shared<LogThread>(idx));
    }
    for (uint32_t idx = 0; idx < thread_num_; ++idx) {
        thread_group_[idx]->Start();
    }
}

void LogManager::StopAndJoin() {
    for (uint32_t idx = 0; idx < thread_num_; ++idx) {
        thread_group_[idx]->StopAndJoin();
    }
}
////////////////////////////////////////////////////////////////////////////////
int LogManager::PushSuccDebug(int uri, const string &name, const string topic, int app_id, const string &info) {
    return thread_group_[uri % thread_num_]->PushSuccDebug(uri, name, topic, app_id, info);
}

int LogManager::PushFailDebug(int uri, const string &name, int app_id, const string &info) {
    return thread_group_[uri % thread_num_]->PushFailDebug(uri, name, app_id, info);
}

}  // namespace debug_log
