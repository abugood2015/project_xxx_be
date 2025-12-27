// Author: Meng
#pragma once

#include <algorithm>
#include <string>

using std::string;

namespace debug_log {
// 单条调试信息的最大长度
static const size_t kSingleDebugInfoMaxLen = 1024;

/**
 * 调试信息: 单条调试信息, 封装了处理线程传递给调试模块的数据.
 */
struct DebugItem {
    int uri;      // xxx上报事件的标识
    string name;  // 事件的名称
    string topic;
    int app_id;
    string info;    // 单条调试信息
    size_t len;     // 信息的长度
    bool b_status;  // 成功解析(true) 还是 解析失败(false)？

    DebugItem(int _uri, const string& _name, const string& _topic, int _app_id, const string& _info)
        : uri(_uri), name(_name), topic(_topic), app_id(_app_id), info(_info), len(_info.size()), b_status(true) {}
    DebugItem(int _uri, const string& _name, int _app_id, const string& _info)
        : uri(_uri), name(_name), app_id(_app_id), info(_info), len(_info.size()), b_status(false) {}
    ~DebugItem() {}
};

}  // namespace debug_log

