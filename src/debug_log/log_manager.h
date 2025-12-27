// Author: Meng
#pragma once

#include <butil/logging.h>

#include <memory>
#include <string>
#include <vector>

#include "debug_item.h"
#include "log_thread.h"
#include "server_config.pb.h"

using std::vector;

namespace debug_log {

/**
 * 日志文件管理器: 单例, 封装了调试模块与其它模块的接口.
 */
class LogManager {
 public:
    /**
     * @brief 构造函数
     */
    LogManager() {}

    /**
     * @brief 析构函数
     */
    ~LogManager() {}

 public:
    /**
     * @brief 初始化
     *
     * @param `conf` 配置对象
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int Init(const xxx::pb3::DebugEnv &conf);

    /**
     * @brief 启动线程
     */
    void Start();

    /**
     * @brief 停止并等待线程退出
     */
    void StopAndJoin();

 public:
    /**
     * @brief 推送单条成功解析日志到日志模块.
     * 由处理线程调用.
     *
     * @param `uri`    xxx上报事件的标识
     * @param `uri`    xxx上报事件的名称
     * @param `topic`  上报的topic名称
     * @param `app_id` 所属的app_id
     * @param `info`   单条调试信息
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int PushSuccDebug(int uri, const string &name, const string topic, int app_id, const string &info);

    /**
     * @brief 推送单条失败解析日志到日志模块.
     * 由处理线程调用.
     *
     * @param `uri`    xxx上报事件的标识
     * @param `name`   xxx上报事件的名称
     * @param `app_id` 所属的app_id
     * @param `info`   单条调试信息
     *
     * @return 0: 成功.
     *        -1: 失败.
     */
    int PushFailDebug(int uri, const string &name, int app_id, const string &info);

 private:
    // 配置
    xxx::pb3::DebugEnv conf_;
    // 日志线程数
    uint32_t thread_num_;
    // 日志线程组
    vector<std::shared_ptr<LogThread>> thread_group_;
};

}  // namespace debug_log

