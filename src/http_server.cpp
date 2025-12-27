// Author: LarryMeng, User, User, User.

#include "http_server.h"

#include <sys/time.h>
#include <butil/logging.h>

#include <set>
#include <iterator>
#include <vector>
#include <map>
#include <fstream>
#include <iostream>
#include <utility>

#include "im_common/request.h"
#include "tools/utility.h"
#include "tools/aeshelper.h"
#include "tools/GZipCodec.h"
#include "xxx/bvar_wrapper.h"

namespace xxx {

#define SEND_KAFKA_TOPIC_SUFFIX "_realtime"
#define MAX_JSON_OBJECT_SIZE 10000
#define MAX_JSON_LENGTH 800000

static xxx::BvarCountRecorder g_msgid_dup_counter("svar_msgid_dup_counter");
static xxx::BvarCountRecorder g_check_msgid_fail_counter("svar_check_msgid_fail_counter");
static bvar::LatencyRecorder g_check_msgid_latency("svar_check_msgid_latency");

HttpServiceImpl::HttpServiceImpl()
    : m_serverConfig(NULL)
    , m_eventConfig(NULL)
    , m_eventCounter(NULL)
    , dup_rng_(time(0))
    , dup_det_threshold_(10)
    , kUuidStr((boost::uuids::to_string(boost::uuids::random_generator()()))) {
    m_msgid.store(0);
    pb_req_counter_.store(0);
}

HttpServiceImpl::~HttpServiceImpl() {}

bool HttpServiceImpl::Init(xxxHttpBackendConf* server_config, EventConfigManager* event_config, EventCounter* counter,
                           uint32_t group_id) {
    m_serverConfig    = server_config;
    m_eventConfig     = event_config;
    m_eventCounter    = counter;
    service_group_id_ = group_id;

    if (server_config->redis_dedup_conf().need_remove_dup() &&
        !message_deduplicator_.init(m_serverConfig->redis_dedup_conf().redis_conf().name(),
                                    m_serverConfig->redis_dedup_conf().msgid_cache_prefix(),
                                    m_serverConfig->redis_dedup_conf().msgid_cache_ttl())) {
        LOG(ERROR) << "Fail to init message deduplicator";
        return false;
    }
    m_init_time        = time(NULL);
    m_local_ip         = getlocalip();
    m_channel          = Utils::s_rchannel;
    dup_det_threshold_ = server_config->redis_dedup_conf().dup_det_threshold();

    // yy_to_pb
    if (xxx::Singleton<conversion_event::ConversionEvent>::get()->IsEnable()) {
        bool bret = msg_id_generator_.init(server_config->yy_to_pb().machine_id_path());
        if (!bret) {
            std::abort();
        }
    }

    return true;
}
////////////////////////////////////////////////////////////////////////////////
void HttpServiceImpl::Ping(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
                           google::protobuf::Closure* done) {
    brpc::ClosureGuard done_guard(done);
    brpc::Controller* cntl = static_cast<brpc::Controller*>(cntl_base);
    cntl->response_attachment().append("OK");
}

void HttpServiceImpl::Echo(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
                           google::protobuf::Closure* done) {
    // This object helps you to call done->Run() in RAII style. If you need
    // to process the request asynchronously, pass done_guard.release().
    brpc::ClosureGuard done_guard(done);

    brpc::Controller* cntl = static_cast<brpc::Controller*>(cntl_base);

    // 入口处随机过滤
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch() &&
        xxx::Singleton<EntranceRandomDiscard>::get()->RandomFilter()) {
        response(cntl, true);
        return;
    }

    std::string ip = getIp(cntl);
    if (!Encrypt(cntl)) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:can't decrypt data.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    if (!Decompress(cntl)) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:can't decompress data.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    // @2024/05/31 直传消息队列改造：智能指针，以便在各个Kafka/Pulsar集群共享。
    std::shared_ptr<AsyncJob> p_job = std::make_shared<AsyncJob>();
    p_job->api_type                 = APIType::HTTP;
    p_job->cntl                     = cntl;
    p_job->done                     = done;

    std::string input;
    cntl->request_attachment().copy_to(&input);

    ParaExt ext;
    // HTTP服务需要发送region信息
    ext.is_send_region = true;
    // 传输通道及http机房号
    ext.xxx_channel = xxx_CHANNEL_HTTP;
    ext.fe_group_id   = service_group_id_;
    int result        = onDataRecv(input.c_str(), input.size(), ip.c_str(), time(NULL), ext, p_job);
    if (SUCCEED == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
        // @2024/05/31: 直传消息队列改造：异步处理, 确保正常退出CallMethod时不会调用done->Run()。
        done_guard.release();
    } else if (DATA_IGNORED_BY_FILTERS == result) {
        response(cntl, true);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
    } else {
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
    }
}

// Interface for http json
void HttpServiceImpl::JsonHttp(google::protobuf::RpcController* cntl_base, const HttpRequest*, HttpResponse*,
                               google::protobuf::Closure* done) {
    // This object helps you to call done->Run() in RAII style. If you need
    // to process the request asynchronously, pass done_guard.release().
    brpc::ClosureGuard done_guard(done);

    brpc::Controller* cntl = static_cast<brpc::Controller*>(cntl_base);

    // 入口处随机过滤
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch() &&
        xxx::Singleton<EntranceRandomDiscard>::get()->RandomFilter()) {
        response(cntl, true);
        return;
    }

    std::string ip = getIp(cntl);
    if (!Encrypt(cntl)) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:can't decrypt data.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    if (!Decompress(cntl)) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:can't decompress data.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    // 获取Query String中的uri参数和app_id参数
    const std::string* uri    = cntl->http_request().uri().GetQuery("uri");
    const std::string* app_id = cntl->http_request().uri().GetQuery("aid");
    if (uri == NULL || app_id == NULL) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:url content error.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    std::string input;
    cntl->request_attachment().copy_to(&input);
    if (input.size() > MAX_JSON_LENGTH) {
        LOG(ERROR) << "IP:" << ip << "|ErrMsg:http request body size beyond limit.";
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
        return;
    }

    // @2024/05/31 直传消息队列改造：智能指针，以便在各个Kafka/Pulsar集群共享。
    std::shared_ptr<AsyncJob> p_job = std::make_shared<AsyncJob>();
    p_job->api_type                 = APIType::HTTP;
    p_job->cntl                     = cntl;
    p_job->done                     = done;

    ParaExt ext;
    // HTTP服务需要发送region信息
    ext.is_send_region = true;
    // 传输通道及http机房号
    ext.xxx_channel = xxx_CHANNEL_HTTP;
    ext.fe_group_id   = service_group_id_;
    int result        = onDataRecv(input.c_str(), ip.c_str(), time(NULL), *uri, *app_id, ext, p_job);
    if (SUCCEED == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
        // @2024/05/31: 直传消息队列改造：异步处理，确保正常退出CallMethod时不会调用done->Run()。
        done_guard.release();
    } else if (DATA_IGNORED_BY_FILTERS == result) {
        response(cntl, true);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
    } else {
        response(cntl, false);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
    }
}

void HttpServiceImpl::EchoBrpcCommon(google::protobuf::RpcController* controller, const LogCommonReqRaw* request,
                                     LogCommonResRaw* response, google::protobuf::Closure* done) noexcept {
    brpc::ClosureGuard done_guard(done);
    brpc::Controller* cntl = static_cast<brpc::Controller*>(controller);

    // 入口处随机过滤
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch() &&
        xxx::Singleton<EntranceRandomDiscard>::get()->RandomFilter()) {
        response->set_succeed(true);
        return;
    }

    // added @2021/07/17: 统计FE
    m_eventCounter->AddFeMetrics(request->fe_group_id(), request->appid(), request->payload().size());

    uint64_t msgid = request->msg_id();
    if (m_serverConfig->redis_dedup_conf().need_remove_dup() &&
        msgid != 0) {  // msg_id 不为0说明是从FE上传过来，需要去重
        do {
            xxx::BvarLatencyRecorderGuard latency_guard(g_check_msgid_latency);
            bool is_existed = false;
            if (request->retry_num() > 0) {  // 重发的消息
                is_existed = message_deduplicator_.JudgeMsgId(msgid);
            }
            if (is_existed) {
                g_msgid_dup_counter.count();
                response->set_succeed(true);
                ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
                return;
            }
        } while (0);
    }

    std::string rip = request->rip();
    if (rip.empty()) {
        rip = butil::ip2str(cntl->remote_side().ip).c_str();
    }
    time_t rtime = request->timestamp();
    if (0 == rtime) {
        rtime = time(NULL);
    }

    // @2020/08/29 新增: brpc接口添加AES解密功能
    std::string payload = request->payload();
    if (request->is_encrypt()) {
        std::string unEncrypt;
        if (!aes_cbc_decrypt(payload.c_str(), payload.size(), m_serverConfig->service_conf().encrypt_key(),
                             m_serverConfig->service_conf().encrypt_iv(), unEncrypt)) {
            LOG(ERROR) << "IP:" << rip << "|ErrMsg:can't decrypt data.";
            response->set_succeed(false);
            response->set_message(setResMessage(DECRYPT_FAILED));
            ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
            return;
        }
        payload = unEncrypt;
    }

    // @2024/05/31 直传消息队列改造：智能指针，以便在各个Kafka/Pulsar集群共享。
    std::shared_ptr<AsyncJob> p_job = std::make_shared<AsyncJob>();
    p_job->api_type                 = APIType::BRPC_COMM;
    p_job->cntl                     = cntl;
    p_job->done                     = done;
    p_job->brpc_comm_resp           = response;

    ParaExt ext;
    // tcp服务不需要发送region信息(@2020/08/04改为需要因为需要按app_id统计数据)
    ext.is_send_region = true;
    // 传输通道及FE机房号
    ext.xxx_channel = xxx_CHANNEL_BRPC;
    ext.fe_group_id   = request->fe_group_id();
    int result = onDataRecv(request->uri(), payload, rip.c_str(), std::to_string(request->appid()), rtime, ext, p_job);
    if (SUCCEED == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
        // @2024/05/31: 直传消息队列改造：异步处理，确保正常退出CallMethod时不会调用done->Run()。
        done_guard.release();
    } else if (DATA_IGNORED_BY_FILTERS == result) {
        response->set_succeed(true);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
    } else {
        response->set_succeed(false);
        response->set_message(setResMessage(result));
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
    }

    // 以下是新的去重方法
    if (m_serverConfig->redis_dedup_conf().need_remove_dup() && msgid != 0 &&
        request->send_tm() > 0) {  // msg_id 不为0说明是从FE上传过来，需要去重.
        uint64_t now_tm = get_current_epoch_millis();
        uint64_t det    = 0;
        if (now_tm > request->send_tm()) {
            det = now_tm - request->send_tm();
        }
        if (det >= dup_det_threshold_) {  // 只缓存满足条件的消息id
            message_deduplicator_.SaveMsgId(msgid);
        }
    }
}

void HttpServiceImpl::EchoTransfer(google::protobuf::RpcController* controller, const TransferRequest* request,
                                   TransferResponse* response, google::protobuf::Closure* done) {
    brpc::ClosureGuard done_guard(done);
    brpc::Controller* cntl = static_cast<brpc::Controller*>(controller);

    response->set_msgid(request->msgid());

    // 入口处随机过滤
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch() &&
        xxx::Singleton<EntranceRandomDiscard>::get()->RandomFilter()) {
        return;
    }

    ParaExt ext;
    // 非欧洲FE来过的请求需要发送region信息
    ext.is_send_region = true;
    // 去重
    if (m_serverConfig->redis_dedup_conf().need_remove_dup()) {
        ext.need_remove_dup = true;
    }
    // Fe重传的次数
    ext.fe_retry_num = request->retry_num();
    ext.fe_send_tm   = request->send_tm();
    // 传输通道及FE机房号
    ext.xxx_channel = xxx_CHANNEL_FE;
    ext.fe_group_id   = request->fe_group_id();

    const string& rip = request->rip();
    if (ext.need_remove_dup) {
        do {
            xxx::BvarLatencyRecorderGuard latency_guard(g_check_msgid_latency);
            bool is_existed = false;
            if (ext.fe_retry_num > 0) {  // 重发的消息
                is_existed = message_deduplicator_.JudgeMsgId(request->msgid());
            }
            if (is_existed) {
                g_msgid_dup_counter.count();
                return;
            }
        } while (0);
    }

    const char* dealData = request->payload().c_str();
    size_t dealSize      = request->payload().size();
    std::string tmpDec, tmpUncomp;

    if (request->isencrypt()) {
        if (!aes_cbc_decrypt(dealData, dealSize, m_serverConfig->service_conf().encrypt_key(),
                             m_serverConfig->service_conf().encrypt_iv(), tmpDec)) {
            LOG(ERROR) << "IP:" << rip << "|ErrMsg:can't decrypt data.";
            ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
            return;
        }
        dealData = tmpDec.c_str();
        dealSize = tmpDec.size();
    }

    if (request->iscompress()) {
        if (!GZipCodec::Uncompress(dealData, dealSize, tmpUncomp)) {
            LOG(ERROR) << "IP:" << rip << "|ErrMsg:can't decompress data.";
            ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
            return;
        }
        dealData = tmpUncomp.c_str();
        dealSize = tmpUncomp.size();
    }

    // @2024/05/31 直传消息队列改造：智能指针，以便在各个Kafka/Pulsar集群共享。
    std::shared_ptr<AsyncJob> p_job = std::make_shared<AsyncJob>();
    p_job->api_type                 = APIType::FE;
    p_job->cntl                     = cntl;
    p_job->done                     = done;
    p_job->fe_resp                  = response;

    int result = onDataRecv(dealData, dealSize, rip.c_str(), request->timestamp(), ext, p_job);
    if (SUCCEED == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
        // @2024/05/31: 直传消息队列改造：异步处理，确保正常退出CallMethod时不会调用done->Run()。
        done_guard.release();
    } else if (DATA_IGNORED_BY_FILTERS == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
    } else {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
    }

    /////////////////////////////////////////////////////// 以下代码是新的去重方法
    if (ext.need_remove_dup) {
        if (ext.fe_send_tm > 0) {
            uint64_t now_tm = get_current_epoch_millis();
            uint64_t det    = 0;
            if (now_tm > ext.fe_send_tm) {
                det = now_tm - ext.fe_send_tm;
            }
            if (det >= dup_det_threshold_) {  // 只缓存满足条件的消息id
                message_deduplicator_.SaveMsgId(request->msgid());
            }
        }
    }
}

void HttpServiceImpl::EchoBrpcJson(google::protobuf::RpcController* controller, const JsonRequest* request,
                                   JsonResponse* response, google::protobuf::Closure* done) {
    brpc::ClosureGuard done_guard(done);
    brpc::Controller* cntl = static_cast<brpc::Controller*>(controller);

    // 入口处随机过滤
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch() &&
        xxx::Singleton<EntranceRandomDiscard>::get()->RandomFilter()) {
        response->set_succeed(true);
        return;
    }

    // added @2021/07/17: 统计FE
    m_eventCounter->AddFeMetrics(request->fe_group_id(), atoi(request->appid().c_str()), request->payload().size());

    uint64_t msgid = request->msg_id();
    if (m_serverConfig->redis_dedup_conf().need_remove_dup() && msgid != 0) {
        do {
            xxx::BvarLatencyRecorderGuard latency_guard(g_check_msgid_latency);
            bool is_existed = false;
            if (request->retry_num() > 0) {  // 重发的消息
                is_existed = message_deduplicator_.JudgeMsgId(msgid);
            }
            if (is_existed) {
                g_msgid_dup_counter.count();
                response->set_succeed(true);
                ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
                return;
            }
        } while (0);
    }

    const char* dealData = request->payload().c_str();
    size_t dealSize      = request->payload().size();
    std::string tmpDec, tmpUncomp;

    if (request->isencrypt()) {
        if (!aes_cbc_decrypt(dealData, dealSize, m_serverConfig->service_conf().encrypt_key(),
                             m_serverConfig->service_conf().encrypt_iv(), tmpDec)) {
            LOG(ERROR) << "IP:" << request->rip() << "|ErrMsg:can't decrypt data.";
            ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
            return;
        }
        dealData = tmpDec.c_str();
        dealSize = tmpDec.size();
    }

    if (request->iscompress()) {
        if (!GZipCodec::Uncompress(dealData, dealSize, tmpUncomp)) {
            LOG(ERROR) << "IP:" << request->rip() << "|ErrMsg:can't decompress data.";
            ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
            return;
        }
        dealData = tmpUncomp.c_str();
        dealSize = tmpUncomp.size();
    }

    // @2024/05/31 直传消息队列改造：智能指针，以便在各个Kafka/Pulsar集群共享。
    std::shared_ptr<AsyncJob> p_job = std::make_shared<AsyncJob>();
    p_job->api_type                 = APIType::BRPC_JSON;
    p_job->cntl                     = cntl;
    p_job->done                     = done;
    p_job->brpc_json_resp           = response;

    ParaExt ext;
    // HTTP服务需要发送region信息
    ext.is_send_region = true;
    // 传输通道及FE机房号
    ext.xxx_channel = xxx_CHANNEL_FE;
    ext.fe_group_id   = request->fe_group_id();
    int result = onDataRecv(dealData, request->rip().c_str(), request->timestamp(), request->uri(), request->appid(),
                            ext, p_job);
    if (SUCCEED == result) {
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
        // @2024/05/31: 直传消息队列改造：异步处理，确保正常退出CallMethod时不会调用done->Run()。
        done_guard.release();
    } else if (DATA_IGNORED_BY_FILTERS == result) {
        response->set_succeed(true);
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestSucc();
    } else {
        response->set_succeed(false);
        response->set_message(setResMessage(result));
        ::xxx::Singleton<BvarRequestRecorder>::get()->AddRequestFail();
    }

    // 以下是新的去重方法
    if (m_serverConfig->redis_dedup_conf().need_remove_dup() && msgid != 0 &&
        request->send_tm() > 0) {  // msg_id 不为0说明是从FE上传过来，需要去重.
        uint64_t now_tm = get_current_epoch_millis();
        uint64_t det    = 0;
        if (now_tm > request->send_tm()) {
            det = now_tm - request->send_tm();
        }
        if (det >= dup_det_threshold_) {  // 只缓存满足条件的消息id
            message_deduplicator_.SaveMsgId(msgid);
        }
    }
}

void HttpServiceImpl::FeMachine(google::protobuf::RpcController* controller, const FeMachineReq* request,
                                FeMachineResp* response, google::protobuf::Closure* done) {
    // This object helps you to call done->Run() in RAII style. If you need
    // to process the request asynchronously, pass done_guard.release().
    brpc::ClosureGuard done_guard(done);

    // 根据ip获取机器id
    int machine_id;
    bool bret = mysql_.GetYyFeId(request->ip(), &machine_id);
    if (bret) {
        response->set_succed(true);
        response->set_machine_id(machine_id);
    } else {
        response->set_succed(false);
        response->set_reason("Get YyMachineId from mysql failed!");
        LOG(ERROR) << "Get YyMachineId from mysql failed! ip: " << request->ip();
    }
}
////////////////////////////////////////////////////////////////////////////////
// 获取客户的IP
inline string HttpServiceImpl::getIp(brpc::Controller* cntl) {
    std::string ip;
    const std::string* remoteAddr  = cntl->http_request().GetHeader("X-Real-IP");
    const std::string* forwardAddr = cntl->http_request().GetHeader("X-Forwarded-For");
    if (!forwardAddr && remoteAddr) {
        ip = *remoteAddr;
    } else if (forwardAddr && forwardAddr->size() > 0) {
        const char* pos = strchr(forwardAddr->c_str(), ',');
        if (pos)
            ip.assign(forwardAddr->c_str(), pos - forwardAddr->c_str());
        else
            ip.assign(forwardAddr->c_str());
    } else {
        ip = butil::ip2str(cntl->remote_side().ip).c_str();
    }

    return ip;
}

// 解密数据
inline bool HttpServiceImpl::Encrypt(brpc::Controller* cntl) {
    const std::string* encAes = cntl->http_request().uri().GetQuery("encrypt");
    if (encAes && *encAes == "1") {
        butil::IOBuf unEncrypt;
        if (!aes_cbc_decrypt(cntl->request_attachment(), m_serverConfig->service_conf().encrypt_key(),
                             m_serverConfig->service_conf().encrypt_iv(), unEncrypt)) {
            return false;
        }
        cntl->request_attachment().swap(unEncrypt);
    }
    return true;
}

// 解压数据
inline bool HttpServiceImpl::Decompress(brpc::Controller* cntl) {
    const std::string* encoding = cntl->http_request().GetHeader("Content-Encoding");
    if (encoding && *encoding == "gzip") {
        butil::IOBuf uncompressed;
        if (!brpc::policy::GzipDecompress(cntl->request_attachment(), &uncompressed)) {
            return false;
        }
        cntl->request_attachment().swap(uncompressed);
    }
    return true;
}

// 应答请求
inline void HttpServiceImpl::response(brpc::Controller* cntl, bool success) {
    if (!success) {
        cntl->SetFailed(brpc::EREQUEST, " ");
    }
    cntl->http_response().set_content_type("application/json");
}

// 解析及发送数据
int HttpServiceImpl::procData(URI_TYPE uri, const Unpack& up, const char* ip, const string& app_id, time_t timestamp,
                              const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) noexcept {
    try {
        size_t up_size = up.size();
        // 根据uri获取事件配置，加读锁
        EventConfigElem* confElem = m_eventConfig->GetEventConfigElem(uri);
        if (!confElem) {
            LOG(ERROR) << "IP:" << ip << "|request uri invalid, uri:" << uri;
            return REQUEST_URI_INVALID;
        }

        // app_id不为空，填充有效的app_id
        if (app_id != "") {
            if (!m_eventConfig->IfAppIdValid(atoi(app_id.c_str()))) {
                LOG(ERROR) << "IP:" << ip << "|AppId:" << app_id << " invalid, uri:" << uri;
                // 释放读锁
                m_eventConfig->ReleaseEventConfigElem();
                return APP_ID_INVALID;
            }
        }

        // 初始化解析结果缓存对象
        ResultCache result;
        result.Ip                  = ip;
        result.Uri                 = uri;
        result.Topic               = confElem->Topic;
        result.Timestamp           = timestamp;
        result.IsSeparate          = false;
        result.isAllFilter         = false;
        result.needSendKafka       = false;
        result.needSendAloneRecord = false;
        result.needSendNewKafka    = false;
        result.IsCommonEvent       = confElem->Is_Common;
        result.rchannel            = m_channel;
        result.backend_timestamp   = time(NULL);
        result.backend_ip          = m_local_ip;
        result.AppId               = confElem->app_id;
        result.event_name          = confElem->Event_Name;
        // added @2023/05/22: yy_to_pb
        result.event_id = confElem->event_id;
        // 通过event_id判断该事件是否需要转化为PB
        uint32_t pb_event_id = 0;
        if (xxx::Singleton<conversion_event::ConversionEvent>::get()->IsEnable() &&
            xxx::Singleton<conversion_event::ConversionEvent>::get()->JudgePbEvent(confElem->event_id, &pb_event_id)) {
            confElem->need_convert_pb = true;
            result.need_convert_pb    = true;
            result.pb_event_id        = pb_event_id;
            // 根据yy字段信息初始化ResultCache里边的字段列表column_list
            confElem->InitYYColumnConfigElem(&(result.column_list));
        }

        // 解析包数据到结果缓存对象
        if (!confElem->ExtractPacketToResultCache(up, result, m_serverConfig->service_conf().is_test_mode(),
                                                  app_id == "" ? confElem->Topic_Appid_Suffix : app_id)) {
            // 解析失败释放读锁
            m_eventConfig->ReleaseEventConfigElem();
            LOG(ERROR) << "IP:" << ip << "|URI:" << uri << "|extract packet to json failed.";

            // 失败的解析也纳入统计
            if (xxx_CHANNEL_FE == ext.xxx_channel || xxx_CHANNEL_HTTP == ext.xxx_channel) {
                m_eventCounter->AddFeMetrics(ext.fe_group_id, atoi(result.AppId.c_str()), up_size);
            }
            m_eventCounter->AddAppTrafficMetrics(ext.fe_group_id, atoi(result.AppId.c_str()), up_size);

            return EXTRACT_PACKET_TO_JSON_FAILED;
        }
        // 解析完成释放读锁
        m_eventConfig->ReleaseEventConfigElem();

        // fixed @2022/05/26:
        // 由于事件复用机制, 在调用ExtractPacketToResultCache()之后才能确定Http上报事件的app_id值!
        // added @2021/07/19: FE-BE通道下的FE机房统计信息
        if (xxx_CHANNEL_FE == ext.xxx_channel || xxx_CHANNEL_HTTP == ext.xxx_channel) {
            m_eventCounter->AddFeMetrics(ext.fe_group_id, atoi(result.AppId.c_str()), up_size);
        }
        m_eventCounter->AddAppTrafficMetrics(ext.fe_group_id, atoi(result.AppId.c_str()), up_size);

        // 累加topic事件级别统计
        if (result.IsCommonEvent) {
            m_eventCounter->addCommonEventMetric(result.Topic, up_size, result);
        } else {
            m_eventCounter->addGeneralEventMetric(result.Topic, up_size);
        }

        // 根据IP获取对应的国家信息,累计region事件级别统计
        string region;
        if (ip && ext.is_send_region) {
            region          = m_eventConfig->Ip2region(ip);
            string app_name = m_eventConfig->GetAppNameFromId(atoi(result.AppId.c_str()));
            if (app_name != "") {
                m_eventCounter->addRegionEventMetric(region, up_size, app_name);
            } else {
                LOG(ERROR) << "IP:" << ip << "|AppId:" << result.AppId << "|get app name from appid failed.";
            }
        }
        // @2020/07/01: 增加国家信息
        result.region = region;

        if (result.isAllFilter) {
            // 数据被全部过滤，打日志不做后续处理
            LOG(INFO) << "IP:" << ip << "|URI:" << uri << "|appId:" << result.AppId << "|data ignored by filters";
            return DATA_IGNORED_BY_FILTERS;
        } else {
            return HandleResult(result, ext, p_job);
        }
    } catch (UnpackError& e) {
        LOG(ERROR) << "IP:" << ip << "|unpack request failed, mgs:" << e.what();
        return UNPACK_REQUEST_FAILED;
    }
    return SUCCEED;
}

int HttpServiceImpl::onDataRecv(URI_TYPE uri, const string& input, const char* ip, time_t timestamp, const ParaExt& ext,
                                std::shared_ptr<AsyncJob> p_job) {
    Unpack up(input.c_str(), input.size());
    return procData(uri, up, ip, "", timestamp, ext, p_job);
}

int HttpServiceImpl::onDataRecv(URI_TYPE uri, const string& input, const char* ip, const string& app_id,
                                time_t timestamp, const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) {
    Unpack up(input.c_str(), input.size());
    return procData(uri, up, ip, app_id, timestamp, ext, p_job);
}

int HttpServiceImpl::onDataRecv(const char* inputData, size_t inputSize, const char* ip, time_t timestamp,
                                const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) {
    try {
        Request request(inputData, inputSize);
        request.head();
        URI_TYPE uri = request.uri;

        return procData(uri, request.up, ip, "", timestamp, ext, p_job);
    } catch (UnpackError& e) {
        LOG(ERROR) << "IP:" << ip << "|unpack request failed, mgs:" << e.what();
        return UNPACK_REQUEST_FAILED;
    }
    return SUCCEED;
}

int HttpServiceImpl::onDataRecv(const char* inputData, const char* ip, time_t timestamp, const string& s_uri,
                                const string& s_app_id, const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) {
    try {
        PackBuffer pb;
        Pack pk(pb);
        if (SUCCEED == ExtractJson2char(inputData, &pk, s_uri)) {
            Unpack up(pk.data(), pk.size());
            URI_TYPE uri = atoi(s_uri.c_str());
            return procData(uri, up, ip, s_app_id, timestamp, ext, p_job);
        } else {
            LOG(ERROR) << "IP:" << ip << "|extract Json to char failed. uri=" << s_uri;
            return JSON_PARSE_FAILED;
        }
    } catch (UnpackError& e) {
        LOG(ERROR) << "IP:" << ip << "|unpack request failed, mgs:" << e.what() << ". uri=" << s_uri;
        return UNPACK_REQUEST_FAILED;
    } catch (Json::LogicError& e) {
        LOG(ERROR) << "IP:" << ip << "|extract json failed, mgs:" << e.what() << ". uri=" << s_uri;
        return JSON_PARSE_FAILED;
    }
    return SUCCEED;
}

int HttpServiceImpl::ExtractJson2char(const char* inputData, Pack* pk, const string& s_uri) {
    Json::Reader reader;
    Json::Value root;
    if (!reader.parse(inputData, root)) {
        LOG(ERROR) << "JSON parse error. uri=" << s_uri;
        return JSON_PARSE_FAILED;
    }
    Json::Value::Members mem = root.getMemberNames();
    std::set<JsonObject> json_ob_set;
    // 将Json中的外层对象依据seq字段插入set中进行排序
    if (SUCCEED != Insert2Set(mem, root, &json_ob_set)) {
        LOG(ERROR) << "JSON object insert to set failed. uri=" << s_uri;
        return JSON_PARSE_FAILED;
    }

    // 判断json中对象个数是否超过了限制
    if (json_ob_set.size() > MAX_JSON_OBJECT_SIZE) {
        LOG(ERROR) << "JSON object num beyond limit. uri=" << s_uri;
        return JSON_PARSE_FAILED;
    }
    for (std::set<JsonObject>::iterator iter = json_ob_set.begin(); iter != json_ob_set.end(); iter++) {
        std::string obName = iter->ob_name;
        // 判断类型是否为vector<struct>
        if (root[obName]["type"].asInt() != VECTOR_STRUCT_T) {
            if (SUCCEED != Write2Pack(root, obName, pk)) {
                LOG(ERROR) << "JSON write to pack failed. uri=" << s_uri;
                return JSON_PARSE_FAILED;
            }
        } else {  // 处理vector<struct>类型
            if (root[obName]["value"].type() == Json::arrayValue) {
                // 记录结构体数组的size
                unsigned int cnt = root[obName]["value"].size();
                pk->push_uint32(uint32_t(cnt));
                for (unsigned int i = 0; i < cnt; i++) {
                    // 将每个结构体数据写入pack
                    Json::Value::Members mem2 = root[obName]["value"][i].getMemberNames();
                    // 创建存储struct中对象的set
                    std::set<JsonObject> json_ob_struct_set;
                    if (SUCCEED != Insert2Set(mem2, root[obName]["value"][i], &json_ob_struct_set)) {
                        LOG(ERROR) << "JSON object vector<struct> insert to set failed. uri=" << s_uri;
                        return JSON_PARSE_FAILED;
                    }
                    for (set<JsonObject>::iterator s_iter = json_ob_struct_set.begin();
                         s_iter != json_ob_struct_set.end(); s_iter++) {
                        std::string obStructName = s_iter->ob_name;
                        if (SUCCEED != Write2Pack(root[obName]["value"][i], obStructName, pk)) {
                            LOG(ERROR) << "JSON write vector<struct> to pack failed. uri=" << s_uri;
                            return JSON_PARSE_FAILED;
                        }
                    }
                }
            } else {
                LOG(ERROR) << "JSON vector<struct> type error. uri=" << s_uri;
                return JSON_PARSE_FAILED;
            }
        }
    }
    // 此时数据已打包在pk中
    return SUCCEED;
}

int HttpServiceImpl::Write2Pack(const Json::Value& root, const string& obName, Pack* pk) {
    try {
        if (root[obName].type() == Json::objectValue) {
            if (root[obName]["type"].type() != Json::intValue) {
                LOG(ERROR) << "JSON object type error. f: " << obName;
                return JSON_PARSE_FAILED;
            }
            int type = root[obName]["type"].asInt();
            switch (type) {
                case UINT8_T: {
                    if (root[obName]["value"].type() == Json::uintValue ||
                        root[obName]["value"].type() == Json::intValue) {
                        pk->push_uint8(uint8_t(root[obName]["value"].asUInt()));
                        break;
                    } else {
                        LOG(ERROR) << "JSON uint8_t type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case UINT16_T: {
                    if (root[obName]["value"].type() == Json::uintValue ||
                        root[obName]["value"].type() == Json::intValue) {
                        pk->push_uint16(uint16_t(root[obName]["value"].asUInt()));
                        break;
                    } else {
                        LOG(ERROR) << "JSON uint16_t type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case UINT32_T: {
                    if (root[obName]["value"].type() == Json::uintValue ||
                        root[obName]["value"].type() == Json::intValue) {
                        pk->push_uint32(root[obName]["value"].asUInt());
                        break;
                    } else {
                        LOG(ERROR) << "JSON uint32_t type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case UINT64_T: {
                    if (root[obName]["value"].type() == Json::uintValue ||
                        root[obName]["value"].type() == Json::intValue) {
                        pk->push_uint64(root[obName]["value"].asUInt64());
                        break;
                    } else if (Json::stringValue == root[obName]["value"].type()) {
                        // added @2021/02/23: 允许以字符串类型传递64位整数值,
                        // 以解决用js生成json串时无法正确生成64位整数值的问题.
                        pk->push_uint64(strtoull(root[obName]["value"].asString().c_str(), NULL, 10));
                    } else {
                        LOG(ERROR) << "JSON uint64_t type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case STRING_T: {
                    if (root[obName]["value"].type() == Json::stringValue) {
                        std::string str = root[obName]["value"].asString();
                        *pk << str;
                        break;
                    } else {
                        LOG(ERROR) << "JSON string type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case VECTOR_T: {
                    if (root[obName]["value"].type() == Json::arrayValue) {
                        unsigned int cnt = root[obName]["value"].size();
                        std::vector<string> vec;
                        for (unsigned int i = 0; i < cnt; i++) {
                            if (root[obName]["value"][i].type() == Json::stringValue) {
                                std::string str = root[obName]["value"][i].asString();
                                vec.push_back(str);
                            } else {
                                LOG(ERROR) << "JSON vector<string> string type error. f: " << obName;
                                return JSON_PARSE_FAILED;
                            }
                        }
                        marshal_container(*pk, vec);
                        break;
                    } else {
                        LOG(ERROR) << "JSON vector<string> type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                case MAP_T: {
                    if (root[obName]["value"].type() == Json::objectValue) {
                        std::map<string, string> mp;
                        Json::Value::Members mem1 = root[obName]["value"].getMemberNames();
                        // map字段无需进行排序操作
                        for (Json::Value::Members::iterator iter = mem1.begin(); iter != mem1.end(); iter++) {
                            std::string mpKey = *iter;
                            if (root[obName]["value"][mpKey]["value"].type() == Json::stringValue) {
                                std::string mpVal = root[obName]["value"][mpKey]["value"].asString();
                                mp.insert(make_pair(mpKey, mpVal));
                            } else {
                                LOG(ERROR) << "JSON map<string,string> string type error. f: " << obName;
                                return JSON_PARSE_FAILED;
                            }
                        }
                        marshal_container(*pk, mp);
                        break;
                    } else {
                        LOG(ERROR) << "JSON map<string,string> type error. f: " << obName;
                        return JSON_PARSE_FAILED;
                    }
                }
                default: {
                    LOG(ERROR) << "No such json type. f: " << obName;
                    return JSON_PARSE_FAILED;
                }
            }
        }
    } catch (PackError& e) {
        LOG(ERROR) << "JSON Write to pack failed, f: " << obName << ", mgs:" << e.what();
        return JSON_PARSE_FAILED;
    }

    return SUCCEED;
}

int HttpServiceImpl::Insert2Set(const Json::Value::Members& mem, const Json::Value& root,
                                std::set<JsonObject>* json_ob_set) {
    for (Json::Value::Members::const_iterator iter = mem.begin(); iter != mem.end(); iter++) {
        if (root[*iter]["seq"].type() == Json::uintValue || root[*iter]["seq"].type() == Json::intValue) {
            if (root[*iter]["seq"].asInt() == 0) {
                LOG(ERROR) << "JSON object has no seq filed.";
                return JSON_PARSE_FAILED;
            }
            JsonObject member(root[*iter]["seq"].asInt(), *iter);
            json_ob_set->insert(member);
        } else {
            LOG(ERROR) << "JSON object seq type error.";
            return JSON_PARSE_FAILED;
        }
    }
    return SUCCEED;
}

// 填充response message
string HttpServiceImpl::setResMessage(int result) {
    string resMessage;
    switch (result) {
        case SUCCEED: {
            resMessage = "";
            break;
        }
        case REQUEST_URI_INVALID: {
            resMessage = "request uri invalid.";
            break;
        }
        case APP_ID_INVALID: {
            resMessage = "app_id invalid.";
            break;
        }
        case EXTRACT_PACKET_TO_JSON_FAILED: {
            resMessage = "extract packet to jason failed.";
            break;
        }
        case DATA_IGNORED_BY_FILTERS: {
            resMessage = "data ignored by filters.";
            break;
        }
        case UNPACK_REQUEST_FAILED: {
            resMessage = "unpack request failed.";
            break;
        }
        case DATA_WRITE_FAILED: {
            resMessage = "data write file failed.";
            break;
        }
        case SEND_TO_NEW_KAFKA_FAILED: {
            resMessage = "send to new kafka failed.";
            break;
        }
        case DECRYPT_FAILED: {
            resMessage = "decrypt failed.";
            break;
        }
        default:
            resMessage = "unkown error.";
    }
    return resMessage;
}

int HttpServiceImpl::HandleResult(ResultCache& result, const ParaExt& ext, std::shared_ptr<AsyncJob> p_job) {
    // added @2023/05/22: 构造PB数据发送至xxxPB_BE
    if (result.need_convert_pb) {
        // 内存缓存
        boost::shared_ptr<xxx::CacheItem> msg = boost::make_shared<xxx::CacheItem>();

        // 生成消息id
        msg->set_msg_id(msg_id_generator_.nextId());

        // 设置project_id, event_id, payload
        msg->set_project_id(std::atoi(result.AppId.c_str()));  // 要求yy和pb两边的app_id一致!
        msg->set_event_id(result.pb_event_id);
        // 内部中转数据，不需要加密和压缩
        msg->add_payloads(result.pb_payload);
        msg->set_data_format(::xxx::PB);

        msg->set_sdk_language("c++");
        msg->set_sdk_version(m_serverConfig->yy_to_pb().oms_version());
        string req_id = kUuidStr + "_" + std::to_string(pb_req_counter_.fetch_add(1));
        msg->set_sdk_req_id(req_id);
        // 请求时间戳, 单位是毫秒.
        msg->set_sdk_req_ts(butil::gettimeofday_ms());

        // 设置report_channel
        msg->set_report_channel(REPORT_CHANNEL_YY_TO_PB);
        msg->set_fe_group_id(service_group_id_);
        msg->set_fe_ip(Utils::LocalIp());
        // 设置上报方的IP地址
        msg->set_rip(result.Ip);
        // 设置收到上报请求的时间戳, 单位毫秒.
        msg->set_rtime(static_cast<uint64_t>(result.Timestamp * 1000));
        // 设置国家码
        msg->set_country(result.region);

        // 请求计数
        xxx::Singleton<PbBvarRequestRecorder>::get()->request_count();
        // 直接发送BE或者缓存
        xxx::Singleton<AsyncMsgCache>::get()->SendOrCache(msg);
    }

    // 使用shared_ptr通过智能指针减少字符串复制
    EventConfigElem::ExtractResultCacheToJSON(result, &(p_job->send_logs));

    p_job->app_id = std::atoi(result.AppId.c_str());
    xxx::Singleton<mq_cluster::MQClusterManager>::get()->Send(p_job);
    return SUCCEED;
}

inline uint64_t HttpServiceImpl::getUniqMsgId() {
    // 高32位为初始化时的时间戳，避免与未发送的消息msgid重复
    return ((uint64_t)m_init_time << 32) | (m_msgid.fetch_add(1));
}
///////////////////////////////////////////////////////////// end_of_大洲

}  // namespace xxx
