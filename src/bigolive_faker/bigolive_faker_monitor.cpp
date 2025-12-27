// Author: Meng

#include "xxxlive_faker_monitor.h"

namespace xxxlive_faker {

static string format_value(uint32_t val) {
    char sz_buf[128];
    if (val < 10000) {
        snprintf(sz_buf, sizeof(sz_buf), "%u", val);
    } else {
        snprintf(sz_buf, sizeof(sz_buf), "%.2f万", val / 10000.0f);
    }

    return sz_buf;
}

void xxxLiveFakerMonitor::FakerIncrValueMonitor(uint32_t added_num) {
    if (added_num > conf_.faker_incr_value_per_minute()) {
        string title = "增量数值";
        string cont =
            fmt::format("{} > {}", format_value(added_num), format_value(conf_.faker_incr_value_per_minute()));
        SendAlarm(title, cont);
    }
}

void xxxLiveFakerMonitor::FakerIncrRatioMonitor(uint32_t added_num, bool *p_b_exceed) {
    // 先获取当前虚假用户的总量
    uint32_t total_num = 0;
    mysql_.AllxxxLiveFakerUid(&total_num);

    if (0 != total_num) {
        double ratio = (added_num / (total_num + 0.0)) * 100;
        if (ratio > conf_.faker_incr_ratio_per_minute()) {
            string title = "增量比例";
            string cont  = fmt::format("{:.2f} > {}", ratio, conf_.faker_incr_ratio_per_minute());
            SendAlarm(title, cont);
        }
    }

    // 历史存量的告警判断
    *p_b_exceed = false;
    if (total_num >= conf_.faker_max_num()) {
        *p_b_exceed  = true;
        string title = "数量到达上限";
        string cont  = fmt::format("存量={} 超过 阈值={}", total_num, conf_.faker_max_num());
        SendAlarm(title, cont);
    }
}

void xxxLiveFakerMonitor::FakerJudgeRatioMonitor() {
    // 最近一分钟内判断为虚假用户的次数
    uint64_t judge_cnt = judge_cpm_.get_value();
    // 最近一分钟内判断为xxxLive用户的次数
    uint64_t xxxlive_cnt = xxxlive_cpm_.get_value();

    if (0 != xxxlive_cnt) {
        double ratio = (judge_cnt / (xxxlive_cnt + 0.0)) * 100;
        if (ratio > conf_.faker_judge_ratio()) {
            string title = "判断概率";
            string cont  = fmt::format("{:.2f} > {}", ratio, conf_.faker_judge_ratio());
            SendAlarm(title, cont);
        }
    }
}

void xxxLiveFakerMonitor::FakerLoadExceeded(const uint32_t kFakerMaxNum) {
    string title = "数量到达上限";
    string cont  = fmt::format("加载数量 超过 阈值={}", kFakerMaxNum);
    SendAlarm(title, cont);
}
////////////////////////////////////////////////////////////////////////////////
void xxxLiveFakerMonitor::SendAlarm(const string &title, const string &cont) {
    // 随机告警
    int rand_val = rng_() % 100;
    if (rand_val < conf_.faker_alarm_ratio()) {
        string final_title = fmt::format("xxxLive虚假用户暴涨（{}）", title);
        MySingleton<WechatQunRobot>::instance().SendAlarm(final_title, cont);
        LOG(INFO) << final_title << ": " << cont;
    }
}
}  // namespace xxxlive_faker
