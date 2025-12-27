// Author: LarryMeng, User, User, User.
#pragma once

#include <bvar/bvar.h>
#include <string>

class PbBvarRequestRecorder {
 public:
    PbBvarRequestRecorder()
        : _request_count()
        , _send_normal_count()
        , _send_timeout_count()
        , _send_backup_count()
        , _response_count()
        , _fail_count()
        , _request_qpm(&_request_count, 60)
        , _send_normal_qpm(&_send_normal_count, 60)
        , _send_timeout_qpm(&_send_timeout_count, 60)
        , _send_backup_qpm(&_send_backup_count, 60)
        , _response_qpm(&_response_count, 60)
        , _fail_qpm(&_fail_count, 60) {}

    bool init(const std::string& name) { return expose(name) == 0; }

    int expose(const std::string& name) {
        int res = _request_count.expose((name + std::string("_request_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _response_count.expose((name + std::string("_response_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _fail_count.expose((name + std::string("_fail_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_normal_count.expose((name + std::string("_send_normal_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_timeout_count.expose((name + std::string("_send_timeout_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_backup_count.expose((name + std::string("_send_backup_count")).c_str());
        if (res != 0) {
            return res;
        }

        res = _request_qpm.expose((name + std::string("_request_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        res = _response_qpm.expose((name + std::string("_response_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        res = _fail_qpm.expose((name + std::string("_fail_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_normal_qpm.expose((name + std::string("_send_normal_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_timeout_qpm.expose((name + std::string("_send_timeout_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        res = _send_backup_qpm.expose((name + std::string("_send_backup_qpm")).c_str());
        if (res != 0) {
            return res;
        }

        return 0;
    }

    void request_count() { _request_count << 1; }

    void response_count() { _response_count << 1; }

    void send_normal_count() { _send_normal_count << 1; }

    void send_timeout_count(int count = 1) { _send_timeout_count << count; }

    void send_backup_count(int count = 1) { _send_backup_count << count; }

    void fail_count() { _fail_count << 1; }

    int GetLastMinRequest() { return _request_qpm.get_value(); }
    int GetLastMinSendNormal() { return _send_normal_qpm.get_value(); }
    int GetLastMinSendTimeout() { return _send_timeout_qpm.get_value(); }
    int GetLastMinSendBackup() { return _send_backup_qpm.get_value(); }
    int GetLastMinResponse() { return _response_qpm.get_value(); }
    int GetLastMinFail() { return _fail_qpm.get_value(); }

 private:
    // 接收前端的处理请求数
    bvar::Adder<int> _request_count;
    // 接收后直接正常发送的请求数
    bvar::Adder<int> _send_normal_count;
    // memcache里超时发送请求数
    bvar::Adder<int> _send_timeout_count;
    // 发送从filecache里获取的数据请求数
    bvar::Adder<int> _send_backup_count;
    // 接收香港BE返回成功消息数
    bvar::Adder<int> _response_count;
    // 接收香港BE返回失败消息数
    bvar::Adder<int> _fail_count;

    bvar::Window<bvar::Adder<int>> _request_qpm;
    bvar::Window<bvar::Adder<int>> _send_normal_qpm;
    bvar::Window<bvar::Adder<int>> _send_timeout_qpm;
    bvar::Window<bvar::Adder<int>> _send_backup_qpm;
    bvar::Window<bvar::Adder<int>> _response_qpm;
    bvar::Window<bvar::Adder<int>> _fail_qpm;
};

