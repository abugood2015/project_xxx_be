// Author: Meng

#include "robot.h"

int WechatQunRobot::Init(const xxx::pb3::WechatQunRobotConf &conf) {
    options_.protocol   = brpc::PROTOCOL_HTTP;
    options_.timeout_ms = conf.timeout_ms();
    options_.max_retry  = conf.max_retry();

    // 创建Channel
    if (channel_.Init(conf.url().c_str(), &options_) != 0) {
        LOG(ERROR) << "Fail to initialize channel! url: " << conf.url();
        return -1;
    }
    if (important_channel_.Init(conf.important_url().c_str(), &options_) != 0) {
        LOG(ERROR) << "Fail to initialize important-channel! url: " << conf.important_url();
        return -1;
    }

    b_inited_               = true;
    wx_robot_url_           = conf.url();
    important_wx_robot_url_ = conf.important_url();
    return 0;
}
////////////////////////////////////////////////////////////////////////////////
void WechatQunRobot::SendAlarmImpl(const string &title, const string &cont, bool b_important) {
    string _cont = fmt::format(R"(
        >**xxx告警**：【{}】<font color=\"red\">{}</font>
        >**告警内容**：{}
        >**告警机器**：{})",
                               Utils::s_rchannel, title, cont, local_ip_);

    string body = fmt::format(R"(
        {{
            "msgtype": "markdown",
            "markdown": {{
                "content": "{}"
            }}
        }})",
                              _cont);

    SendReq(body.c_str(), b_important);
}

int WechatQunRobot::SendReq(const char *sz_body, bool b_important) {
    if (!b_inited_) {
        return -2;
    }
    brpc::Controller cntl;
    if (b_important) {
        cntl.http_request().uri() = important_wx_robot_url_;  // 设置为待访问的URL
    } else {
        cntl.http_request().uri() = wx_robot_url_;  // 设置为待访问的URL
    }
    cntl.http_request().set_method(brpc::HTTP_METHOD_POST);
    cntl.request_attachment().append(sz_body);

    // Because `done'(last parameter) is NULL, this function waits until
    // the response comes back or error occurs(including timedout).
    if (b_important) {
        important_channel_.CallMethod(NULL, &cntl, NULL, NULL, NULL);
    } else {
        channel_.CallMethod(NULL, &cntl, NULL, NULL, NULL);
    }
    if (cntl.Failed()) {
        LOG(ERROR) << cntl.ErrorText();
        return -1;
    }

    return 0;
}
