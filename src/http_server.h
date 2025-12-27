// Author: LarryMeng, User, User, User.
#pragma once

#include <pthread.h>
#include <gflags/gflags.h>
#include <brpc/server.h>
#include <bvar/bvar.h>
#include <brpc/policy/gzip_compress.h>
#include <xxx/singleton.h>
#include <xxx/config/config.h>
#include <jsoncpp/json.h>

#include <memory>
#include <string>
#include <set>
#include <unordered_map>

#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>
#include <boost/random.hpp>
#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_io.hpp>
#include <boost/uuid/uuid_generators.hpp>

#include "global.h"
#include "event_config_manager.h"
#include "message_deduplicator.h"
#include "yy_to_pb/client/message_id_generator.h"
#include "yy_to_pb/stat/bvar_request_recorder.h"
#include "yy_to_pb/cache/async_msg_cache.h"

#include "async_job.h"
#include "mq_cluster/mq_cluster_manager.h"

#include "server_config.pb.h"
#include "event_counter.h"
#include "bvar_request_recorder.h"
#include "tools/utils.h"
#include "db/mysql_helper.h"

#include "http.pb.h"
#include "xxx_pb.pb.h"

using namespace std;        // NOLINT
using namespace xxx::pb3;  // NOLINT

namespace xxx {

class HttpServiceImpl : public HttpService {
 public:
    /**
     * xxx内部的传输通道
     */
    enum {
        xxx_CHANNEL_NONE = 0,
        xxx_CHANNEL_FE   = 1,  // fe-be
        xxx_CHANNEL_HTTP = 2,  // http-server
        xxx_CHANNEL_BRPC = 3,  // brpc-common
    };
    // 参数的扩展
    struct ParaExt {
        ParaExt()
            : is_send_region(false)
            , need_remove_dup(false)
            , fe_retry_num(0)
            , fe_send_tm(0)
            , xxx_channel(xxx_CHANNEL_NONE)
            , fe_group_id(0) {}
        bool is_send_region;    // 是否需要发送国家信息
        bool need_remove_dup;   // 是否需要消息去重
        uint32_t fe_retry_num;  // fe重传的次数
        uint64_t fe_send_tm;    // fe发送时的时间戳, 单位毫秒.

        int xxx_channel;     // 数据传输通道
        uint32_t fe_group_id;  // FE机房号
    };

 public:
    HttpServiceImpl();
    virtual ~HttpServiceImpl();
    bool Init(xxxHttpBackendConf* server_config, EventConfigManager* event_config, EventCounter* counter,
              uint32_t group_id);

    // Ping接口
    void Ping(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
              google::protobuf::Closure* done);

    // HTTP服务接口
    void Echo(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
              google::protobuf::Closure* done);
    // HTTP上报的Json接口
    void JsonHttp(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
                  google::protobuf::Closure* done);

    // Brpc服务接口，用户上报，xxxFe前端也会跨洲上报。
    void EchoBrpcCommon(google::protobuf::RpcController* controller, const LogCommonReqRaw* request,
                        LogCommonResRaw* response, google::protobuf::Closure* done) noexcept;

    // xxxFe前端的Brpc接口，YY格式，由xxxFe前端跨洲上报。
    void EchoTransfer(google::protobuf::RpcController* controller, const TransferRequest* request,
                      TransferResponse* response, google::protobuf::Closure* done);
    // xxxFe前端的Brpc接口，Json格式，由xxxFe前端跨洲上报。
    void EchoBrpcJson(google::protobuf::RpcController* controller, const JsonRequest* request, JsonResponse* response,
                      google::protobuf::Closure* done);

    // added @2024/01/16: FE获取机器id的接口
    void FeMachine(google::protobuf::RpcController* controller, const FeMachineReq* request, FeMachineResp* response,
                   google::protobuf::Closure* done);

 private:
    // 返回SUCCEED表示成功, 其它都表示失败!
    int onDataRecv(const char* inputData, size_t inputSize, const char* ip, time_t timestamp, const ParaExt& ext,
                   std::shared_ptr<AsyncJob> p_job);
    // 返回SUCCEED表示成功, 其它都表示失败!
    int onDataRecv(URI_TYPE uri, const string& input, const char* ip, time_t timestamp, const ParaExt& ext,
                   std::shared_ptr<AsyncJob> p_job);
    // 返回SUCCEED表示成功, 其它都表示失败!
    int onDataRecv(URI_TYPE uri, const string& input, const char* ip, const string& app_id, time_t timestamp,
                   const ParaExt& ext, std::shared_ptr<AsyncJob> p_job);
    // 返回SUCCEED表示成功, 其它都表示失败!
    int onDataRecv(const char* inputData, const char* ip, time_t timestamp, const string& s_uri, const string& s_app_id,
                   const ParaExt& ext, std::shared_ptr<AsyncJob> p_job);
    // 返回SUCCEED表示成功, 其它都表示失败!
    int procData(URI_TYPE uri, const Unpack& up, const char* ip, const string& app_id, time_t timestamp,
                 const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) noexcept;
    inline string getIp(brpc::Controller* cntl);
    inline bool Encrypt(brpc::Controller* cntl);
    inline bool Decompress(brpc::Controller* cntl);
    inline void response(brpc::Controller* cntl, bool success);

    // 用于保存json对象的结构体
    struct JsonObject {
        int seq_num;
        string ob_name;
        JsonObject(const int& m_seq_num, const string& m_ob_name) {
            this->seq_num = m_seq_num;
            this->ob_name = m_ob_name;
        }
        bool operator<(const struct JsonObject& obj) const { return this->seq_num < obj.seq_num; }
    };
    // 提取http传入Json串
    int ExtractJson2char(const char* inputData, Pack* pk, const string& s_uri);
    int Write2Pack(const Json::Value& root, const string& obName, Pack* pk);
    int Insert2Set(const Json::Value::Members& mem, const Json::Value& root, std::set<JsonObject>* json_ob_set);

    // 处理结果
    // 返回SUCCEED表示成功, 其它都表示失败!
    int HandleResult(ResultCache& result, const ParaExt& ext, std::shared_ptr<AsyncJob> p_job);  // NOLINT

    // 生成消息id
    inline uint64_t getUniqMsgId();

    // 获取message信息
    string setResMessage(int result);

 private:
    xxxHttpBackendConf* m_serverConfig;
    EventConfigManager* m_eventConfig;
    EventCounter* m_eventCounter;
    MessageDeduplicator message_deduplicator_;

    // 用于生成消息id
    uint32_t m_init_time;
    butil::atomic<uint32_t> m_msgid;
    // 保存本机ip
    std::string m_local_ip;
    // 保存本机所属角色
    std::string m_channel;
    // 用于返回code
    enum ReturnCode {
        SUCCEED = 0,  // 显式设置
        REQUEST_URI_INVALID,
        APP_ID_INVALID,
        EXTRACT_PACKET_TO_JSON_FAILED,
        DATA_IGNORED_BY_FILTERS,
        UNPACK_REQUEST_FAILED,
        DATA_WRITE_FAILED,
        SEND_TO_NEW_KAFKA_FAILED,
        JSON_PARSE_FAILED,
        DECRYPT_FAILED,
    };

    // 用于解析JSON串各Key对应Value的类型
    enum elemType { UINT8_T = 1, UINT16_T, UINT32_T, UINT64_T, STRING_T, VECTOR_T, MAP_T, VECTOR_STRUCT_T };

    // 去重的随机数
    boost::mt19937 dup_rng_;
    // FE到BE的耗时超过的阈值
    uint64_t dup_det_threshold_;

    // 所在的机房id
    uint32_t service_group_id_;

    // 消息id生成器
    MessageIdGenerator msg_id_generator_;
    // uuid
    const string kUuidStr;
    butil::atomic<uint64_t> pb_req_counter_;

    // mysql对象
    MySQLHelper mysql_;
};

}  // namespace xxx
