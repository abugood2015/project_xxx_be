// Author: Meng
#pragma once

#include <butil/logging.h>
#include <bvar/bvar.h>

#include <string>
#include <boost/random.hpp>

#include "server_config.pb.h"
#include "db/mysql_helper.h"
#include "tools/my_singleton.h"
#include "wechat_robot/robot.h"

using std::string;

namespace xxxlive_faker {

/**
 * xxxLive虚假用户监控器.
 */
class xxxLiveFakerMonitor {
 public:
    /**
     * @brief 默认构造函数
     */
    xxxLiveFakerMonitor()
        : judge_count_()
        , xxxlive_count_()
        , judge_cpm_(&judge_count_, 60)
        , xxxlive_cpm_(&xxxlive_count_, 60)
        , rng_(time(0)) {
        // bvar曝光
        judge_count_.expose("xxxLiveFakerThread_judge_count");
        xxxlive_count_.expose("xxxLiveFakerThread_xxxlive_count");
        judge_cpm_.expose("xxxLiveFakerThread_judge_cpm");
        xxxlive_cpm_.expose("xxxLiveFakerThread_xxxlive_cpm");
    }

    /**
     * @brief 初始化
     *
     * @param `conf` 配置
     */
    void Init(const xxx::pb3::WechatQunRobotConf &conf) { conf_ = conf; }

 public:
    /**
     * @brief 累加判断为虚假用户的次数
     */
    void AddJudgeCount() { judge_count_ << 1; }

    /**
     * @brief 累加判断为xxxLive用户的次数
     */
    void AddxxxLiveCount() { xxxlive_count_ << 1; }

 public:
    /**
     * @brief 虚假用户增量数值的监控
     *
     * @param `added_num` 新增的用户数
     */
    void FakerIncrValueMonitor(uint32_t added_num);

    /**
     * @brief 虚假用户增量比例的监控
     *
     * @param `added_num`  新增的用户数
     * @param `p_b_exceed` 保存历史存量数据是否超过阈值.
     */
    void FakerIncrRatioMonitor(uint32_t added_num, bool *p_b_exceed);

    /**
     * @brief 虚假用户概率的监控
     */
    void FakerJudgeRatioMonitor();

    /**
     * @brief 虚假用户的加载数量超过阈值
     *
     * @param `kFakerMaxNum` 阈值
     */
    void FakerLoadExceeded(const uint32_t kFakerMaxNum);

 private:
    /**
     * @brief 向微信机器人发送告警
     *
     * @param `title` 标题
     * @param `cont`  内容
     */
    void SendAlarm(const string &title, const string &cont);

 private:
    // 用于判断方面的统计
    bvar::Adder<uint64_t> judge_count_;                 // 判断为虚假用户的计数器
    bvar::Adder<uint64_t> xxxlive_count_;              // 判断为xxxLive用户的计数器
    bvar::Window<bvar::Adder<uint64_t>> judge_cpm_;     // 判断为虚假用户的分钟计数器
    bvar::Window<bvar::Adder<uint64_t>> xxxlive_cpm_;  // 判断为xxxLive用户的分钟计数器

    // 配置
    xxx::pb3::WechatQunRobotConf conf_;
    // 随机数生成器
    boost::mt19937 rng_;

    MySQLHelper mysql_;
};

}  // namespace xxxlive_faker
