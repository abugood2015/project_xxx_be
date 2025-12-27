// Author: Meng
#pragma once

#include <butil/logging.h>
#include <brpc/channel.h>
#include <fmt/core.h>

#include <string>

#include "server_config.pb.h"
#include "tools/utility.h"
#include "tools/utils.h"

using std::string;

/**
 * 微群群告警机器人.
 */
class WechatQunRobot {
 public:
    /**
     * @brief 构造函数
     */
    WechatQunRobot() : b_inited_(false) { local_ip_ = getlocalip(); }

    /**
     * @brief 析构函数
     */
    ~WechatQunRobot() {}

    /**
     * @brief 初始化
     *
     * @param `conf` 配置对象
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int Init(const xxx::pb3::WechatQunRobotConf &conf);

 public:
    /**
     * @brief 向微信机器人发送告警（普通告警）
     *
     * @param `title` 标题
     * @param `cont`  内容
     */
    void SendAlarm(const string &title, const string &cont) { SendAlarmImpl(title, cont, false); }

    /**
     * @brief 向微信机器人发送告警（重要告警）
     *
     * @param `title` 标题
     * @param `cont`  内容
     */
    void SendImportantAlarm(const string &title, const string &cont) { SendAlarmImpl(title, cont, true); }

 private:
    /**
     * @brief 向微信机器人发送告警的具体实现
     *
     * @param `title` 标题
     * @param `cont`  内容
     * @param `b_important` 是否重要告警
     */
    void SendAlarmImpl(const string &title, const string &cont, bool b_important);

    /**
     * @brief 向微信机器人发送请求
     *
     * @param `sz_body` HTTP包体内容
     * @param `b_important` 是否重要告警
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int SendReq(const char *sz_body, bool b_important);

 private:
    // 是否成功初始化
    bool b_inited_;

    // 连接通道, 它代表和一台或一组服务器的交互通道, 可以把Channel视作Client.
    // 可以被所有线程共用, 不需要为每个线程创建独立的Channel, 也不需要用锁互斥.
    // 不过Channel的创建和Init并不是线程安全的, 请确保在Init成功后再被多线程访问, 在没有线程访问后再析构.
    brpc::Channel channel_;
    brpc::Channel important_channel_;  // 重要告警

    // 通道选项, 保存配置参数.
    brpc::ChannelOptions options_;

    // 告警机器人webhook
    string wx_robot_url_;            // 普通告警
    string important_wx_robot_url_;  // 重要告警

    // 当前机器IP
    string local_ip_;
};

