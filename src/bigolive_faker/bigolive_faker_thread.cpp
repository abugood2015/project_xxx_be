// Author: Meng

#include "xxxlive_faker_thread.h"

namespace xxxlive_faker {

void xxxLiveFakerThread::Entry() {
    LOG(INFO) << "xxxLiveFakerThread Start!";

    bool b_first = true;
    try {
        while (b_running_) {
            Handle(b_first);
            b_first = false;
            boost::this_thread::sleep_for(boost::chrono::seconds(60));
        }
    } catch (boost::thread_interrupted&) {
        LOG(INFO) << "Interrupt xxxLiveFakerThread.";
    }

    LOG(INFO) << "xxxLiveFakerThread Exit!";
}

void xxxLiveFakerThread::Handle(bool b_first) {
    if (!(MySQLHelper::HasInit())) {
        return;
    }

    // 判断是否超过阈值
    if (b_exceeded_) {
        return;
    }

    const uint32_t kFakerMaxNum = MySingleton<global::Global>::instance().WechatQunRobotConf().faker_max_num();
    // 从数据库获取有更新的数据
    std::vector<User> vec;
    vec.reserve(kFakerMaxNum);
    uint32_t added_num     = 0;
    time_t tmp_last_modify = last_modify_;
    mysql_.NewxxxLiveFakerUid(&last_modify_, &vec, &added_num, b_first, kFakerMaxNum);

    // 加载的量超过了阈值
    if (static_cast<uint32_t>(vec.size()) >= kFakerMaxNum) {
        MySingleton<xxxLiveFakerMonitor>::instance().FakerLoadExceeded(kFakerMaxNum);
        b_exceeded_ = true;
        LOG(INFO) << "FakerLoadExceeded max_num=" << kFakerMaxNum << ", stop loading!";
    }

    // 加载到双缓冲
    if (!vec.empty()) {
        LOG(INFO) << "NewxxxLiveFakerUid count=" << vec.size();
        if (b_first) {
            MySingleton<dbuf::xxxLiveFakeUserDBuf>::instance().Init(vec);
        } else {
            // 监控
            MySingleton<xxxLiveFakerMonitor>::instance().FakerIncrValueMonitor(added_num);
            bool tmp_exceeded = false;
            MySingleton<xxxLiveFakerMonitor>::instance().FakerIncrRatioMonitor(added_num, &tmp_exceeded);
            // 总量超阈值了
            if (tmp_exceeded) {
                b_exceeded_ = true;
                LOG(INFO) << "FakerTotalExceeded max_num=" << kFakerMaxNum << ", stop loading!";
                // 时间戳不变
                last_modify_ = tmp_last_modify;
            } else {
                MySingleton<dbuf::xxxLiveFakeUserDBuf>::instance().Write(vec);
            }
        }
    }

    // 监控
    MySingleton<xxxLiveFakerMonitor>::instance().FakerJudgeRatioMonitor();
}

}  // namespace xxxlive_faker
