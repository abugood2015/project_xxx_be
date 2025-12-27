// Author: LarryMeng/UserLi
#pragma once

// brpc
#include <brpc/server.h>
#include <brpc/controller.h>

#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>

#include <atomic>
#include <string>
#include <vector>

#include "logutil.pb.h"
#include "http.pb.h"
#include "global.h"

using std::string;
using std::vector;

/**
 * 服务提供的接口类型枚举
 */
enum class APIType : unsigned int {
    HTTP,       // HTTP服务接口 或 HTTP上报的Json接口
    BRPC_COMM,  // Brpc服务接口
    FE,         // xxxFe前端yy格式的Brpc接口
    BRPC_JSON,  // xxxFe前端json格式的Brpc接口
};

/**
 * 异步回复时用到的数据结构
 */
struct AsyncJob {
    // 服务提供的接口类型
    APIType api_type;

    brpc::Controller* cntl;
    google::protobuf::Closure* done;
    xxx::LogCommonResRaw* brpc_comm_resp;  // Brpc服务接口的回复
    xxx::TransferResponse* fe_resp;        // xxxFe前端yy格式Brpc接口的回复
    xxx::JsonResponse* brpc_json_resp;     // xxxFe前端json格式Brpc接口的回复

    uint32_t app_id;

    // 要发送的数据
    vector<std::shared_ptr<xxx::logutil::WalItem>> send_logs;

    // 当前Kafka/Pulsar集群完成回调的计数器
    std::atomic<int> curr_done_cb_counter;
    // 预期回调的次数
    const int kExpectedDoneCbNum;
    // 成功处理的集群个数
    std::atomic<int> succed_counter;
    // 自定义brpc错误码
    static const int EMQDISKERROR = 5001;  // mq和cubefs同时失败

    // 回复上游的策略（配置文件指定）：
    static const int RESP_STRATEGY_DEFAULT = 0;  // 回复成功。
    static const int RESP_STRATEGY_ONE_FAILED = 1;  // 只要同时存在某个mq集群发送+存盘失败，就回复失败。
    static const int RESP_STRATEGY_ALL_FAILED = 2;  // 所有mq集群发送+存盘失败，才回复失败。
    static int s_resp_strategy;
    ////////////////////////////////////////////////////////////////////////////
    /**
     * @brief 构造函数
     */
    AsyncJob() : curr_done_cb_counter(0), kExpectedDoneCbNum(1), succed_counter(0) {}

    /**
     * @brief 设置预期回调的次数
     *
     * @param `expected` 预期回调的次数
     */
    void SetExpected(int expected) { const_cast<int&>(kExpectedDoneCbNum) = expected; }

    /**
     * @brief 判断回调是否结束
     *
     * @param `b_succed`    是否成功处理
     *
     * @returns true: 回调次数已达到
     *         false: 存在尚未回调的行为
     */
    bool Callback(bool b_succed) {
        if (b_succed) {
            succed_counter += 1;
        }

        if (kExpectedDoneCbNum == ++curr_done_cb_counter) {
            return true;
        }
        return false;
    }
    ////////////////////////////////////////////////////////////////////////////
    /**
     * @brief 统一设置异步回复
     *
     * @param `p_job`    异步回复的结构体智能指针
     */
    static void SetAsyncResp(std::shared_ptr<AsyncJob> p_job) {
        bool b_succed = true;
        // kExpectedDoneCbNum为0说明所有集群都被配置过滤了，要排除这种情况再判断。
        if (p_job->kExpectedDoneCbNum > 0) {
            if (RESP_STRATEGY_ONE_FAILED == s_resp_strategy &&
                p_job->kExpectedDoneCbNum != p_job->succed_counter) {  // 至少存在某个集群发送+存盘都失败
                b_succed = false;
            } else if (RESP_STRATEGY_ALL_FAILED == s_resp_strategy &&
                       0 == p_job->succed_counter) {  // 所有集群发送+存盘都失败
                b_succed = false;
            }
        }

        // 成功回复
        if (APIType::HTTP == p_job->api_type) {
            p_job->cntl->http_response().set_content_type("application/json");
            if (!b_succed) {
                p_job->cntl->SetFailed(EMQDISKERROR, " ");
            }
        } else if (APIType::BRPC_COMM == p_job->api_type) {
            p_job->brpc_comm_resp->set_succeed(b_succed);
            if (!b_succed) {
                p_job->brpc_comm_resp->set_errcode(global::Global::kRespErrOfMqDisk);
            }
        } else if (APIType::FE == p_job->api_type) {
            p_job->fe_resp->set_succeed(b_succed);
            if (!b_succed) {
                p_job->fe_resp->set_errcode(global::Global::kRespErrOfMqDisk);
            }
        } else if (APIType::BRPC_JSON == p_job->api_type) {
            p_job->brpc_json_resp->set_succeed(b_succed);
            if (!b_succed) {
                p_job->brpc_json_resp->set_errcode(global::Global::kRespErrOfMqDisk);
            }
        }

        // 析构就会调用done->Run()，从而回复客户端。
        brpc::ClosureGuard done_guard(p_job->done);
    }
};

