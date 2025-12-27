// Author: Larry Meng, User, User.

#include <unistd.h>
#include <xxx/singleton.h>
#include <xxx/core/platform/xxx_server.h>
#include <gflags/gflags.h>
#include <butil/logging.h>

#include "config/config.h"
#include "event_counter.h"
#include "google/protobuf/service.h"
#include "im_common/comm.h"
#include "tools/signalhelper.h"
#include "tools/debugger.h"
#include "global.h"
#include "event_config_manager.h"
#include "http_server.h"
#include "event_update_statistics.h"
#include "timer.h"
#include "kafka_client.h"
#include "bvar_request_recorder.h"
#include "server_config.pb.h"
#include "double_buffering/topic_appid_dbuf.h"
#include "double_buffering/filter_log.h"
#include "double_buffering/appid_name_mapping.h"
#include "exception/exception_client.h"
#include "mq_cluster/mq_cluster_manager.h"

#include "db/mysql_helper.h"
#include "tools/my_singleton.h"
#include "xxxlive_faker/xxxlive_faker_monitor.h"
#include "xxxlive_faker/xxxlive_faker_thread.h"

#include "debug_log/log_manager.h"

#include "tools/utils.h"
#include "wechat_robot/robot.h"
#include "entrance_random_discard.h"

// yy_to_pb
#include "yy_to_pb/cache/async_msg_cache.h"
#include "yy_to_pb/client/be_client.h"
#include "yy_to_pb/stat/bvar_request_recorder.h"
#include "yy_to_pb/thread/msg_reissue_thread.h"
#include "yy_to_pb/thread/file_cache_reissue_thread.h"
#include "yy_to_pb/thread/dump_read_ptr_thread.h"
#include "yy_to_pb/thread/dynamic_speed_manager.h"

using namespace xxx::pb3;  // NOLINT
using xxxlive_faker::xxxLiveFakerMonitor;
using xxxlive_faker::xxxLiveFakerThread;
using debug_log::LogManager;

#define xxx_SERVER_NAME "xxx_http_server"
#define CONFIG_PATH "../conf/config.conf"

xxxHttpBackendConf g_server_config;
EventConfigManager g_event_config_manager;
xxx::HttpServiceImpl g_http_server;
KafkaClient *g_new_kafka_client = NULL;
EventCounter g_event_counter;
EventUpdateStatistics g_event_update_stats;
Timer g_timer;

bool init_redis_service(const std::string &consul_agent_addr, const xxx::pb3::RedisConnectConf &conf);
bool Init();
bool InitPb();
void Start();
void Stop();
void StopPb();

int main(int argc, char *argv[]) {
    google::ParseCommandLineFlags(&argc, &argv, true);

    if (!ReadProtoFromTextFile(CONFIG_PATH, &g_server_config)) {
        std::cerr << "Fail to load conf from config file: " << CONFIG_PATH;
        return 1;
    }

    if (!Init()) {
        return 1;
    }

    xxx::xxxServer xxx_svr(argc, argv, (google::protobuf::Service *)&g_http_server);
    brpc::ServiceOptions svr_opt;
    svr_opt.allow_http_body_to_pb = g_server_config.service_conf().is_brpc() ? true : false;
    svr_opt.ownership             = brpc::SERVER_DOESNT_OWN_SERVICE;
    svr_opt.pb_bytes_to_base64    = false;
    if (!(g_server_config.service_conf().is_brpc())) {  // http接口
        svr_opt.restful_mappings =
            "ping => Ping,"
            "stats => Echo,"
            "json => JsonHttp,"
            "y.gif => Echo";
    }

    xxx_svr.SetServiceOptions(&svr_opt);

    try {
        Start();

        // 运行xxx服务器
        int ret = xxx_svr.Run();
        if (ret) {
            LOG(ERROR) << "xxx::xxxServer run err, ret: " << ret;
            return ret;
        }
        LOG(INFO) << "xxx_svr Run() exit.";

        Stop();
    } catch (std::exception &e) {
        LOG(ERROR) << "Throw a Exception: " << e.what();
        if (g_new_kafka_client) {
            delete g_new_kafka_client;
        }
        return 1;
    }

    LOG(INFO) << "end program.";
    return 0;
}

void Start() {
    LOG(INFO) << "start program...";
    g_timer.Start();
    // 启动: 各个kafka/pulsar集群
    xxx::Singleton<mq_cluster::MQClusterManager>::get()->Start();
    if (g_server_config.wechat_qun_robot_conf().faker_switch()) {
        MySingleton<xxxLiveFakerThread>::instance().Start();
    }

    // 启动调试日志处理线程
    if (g_server_config.debug_env().d_switch()) {
        MySingleton<LogManager>::instance().Start();
    }
}

void Stop() {
    // 停止yy_to_pb
    if (g_server_config.yy_to_pb().conversion_enable()) {
        StopPb();
    }

    // 停止: 各个kafka/pulsar集群
    xxx::Singleton<mq_cluster::MQClusterManager>::get()->Stop();
    g_timer.Stop();
    LOG(INFO) << "timer threads stop.";

    if (g_new_kafka_client) {
        delete g_new_kafka_client;
    }

    if (g_server_config.wechat_qun_robot_conf().faker_switch()) {
        MySingleton<xxxLiveFakerThread>::instance().StopAndJoin();
    }

    // 停止调试日志处理线程
    if (g_server_config.debug_env().d_switch()) {
        MySingleton<LogManager>::instance().StopAndJoin();
    }

    xxx::Singleton<ExceptionClient>::get()->Stop();
}

bool Init() {
    // 初始化渠道
    // brpc=1 加载http事件: "http_backend" 表示BE.
    // brpc=1 加载tcp事件 : "xxx_brpc"   表示BrpcComm.
    // brpc=0 加载http事件: "http_server"  表示HttpServer.
    snprintf(Utils::s_rchannel, sizeof(Utils::s_rchannel),
             g_server_config.service_conf().is_brpc()
                 ? (g_server_config.service_conf().is_http() ? "http_backend" : "xxx_brpc")
                 : "http_server");

    // 初始化Topic多写封装类, 需要放置在开头, 因为后面的初始化需要判断这个选择.
    ::xxx::Singleton<TopicAppidDBuf>::get()->SetEnable(g_server_config.mutil_region_conf().topic_appid_kafka_enable());
    ::xxx::Singleton<FilterLog>::get()->SetEnable(g_server_config.service_conf().filter_log_enable());

    // 初始化yy_to_pb
    xxx::Singleton<conversion_event::ConversionEvent>::get()->SetEnable(false);
    if (g_server_config.yy_to_pb().conversion_enable()) {
        bool bret = InitPb();
        if (!bret) {
            return false;
        }
    }

    if (g_event_config_manager.Init(&g_server_config) == false) {
        return false;
    }

    if (::xxx::Singleton<BvarRequestRecorder>::get()->Init(xxx_SERVER_NAME) == false) {
        LOG(ERROR) << "init bvar request recorder failed.";
        return false;
    }

    if (g_server_config.redis_dedup_conf().need_remove_dup() &&
        init_redis_service(g_server_config.redis_dedup_conf().redis_cluster_consul_agent_addr(),
                           g_server_config.redis_dedup_conf().redis_conf()) == false) {
        LOG(ERROR) << "init redis conn failed.";
        return false;
    }

    // 初始化异常数据发送单例
    if (!xxx::Singleton<ExceptionClient>::get()->Init(g_server_config.pulsar_conf())) {
        LOG(ERROR) << "init exception client failed.";
        return false;
    }
    // 初始化数据库
    MySQLHelper::Init(g_server_config.xxx_yy_db());
    // 初始化微信群告警机器人
    MySingleton<WechatQunRobot>::instance().Init(g_server_config.wechat_qun_robot_conf());
    // 初始化xxxLive虚假用户监控器
    MySingleton<xxxLiveFakerMonitor>::instance().Init(g_server_config.wechat_qun_robot_conf());
    // 初始化全局单例对象
    MySingleton<global::Global>::instance().Init(g_server_config);

    // 初始化
    KafkaFormatHelper::Init(g_server_config);

    g_new_kafka_client = new KafkaClient(g_server_config.kafka_conf().statistics_cluster_brokers(), true);

    xxx::config::SvrConfig *p_cfg = xxx::config::SvrConfig::GetInstance();
    string server_name             = p_cfg->GetName();
    g_event_counter.Init(server_name, g_server_config.service_conf().is_http(), g_new_kafka_client,
                         g_server_config.service_conf().is_send_new_kafka(),
                         g_server_config.service_conf().is_test_mode(), getlocalip());

    g_event_update_stats.Init(g_server_config.service_conf().need_send_system(), &g_event_config_manager,
                              &g_event_counter);

    g_timer.Init(g_server_config, &g_event_update_stats);

    // 初始化: 消息队列集群的全局管理器
    if (!xxx::Singleton<mq_cluster::MQClusterManager>::get()->Init(g_server_config, &g_event_counter)) {
        LOG(ERROR) << "Failed to Init MQClusterManager.";
        return false;
    }

    uint32_t group_id = p_cfg->GetGroupId();
    if (!g_http_server.Init(&g_server_config, &g_event_config_manager, &g_event_counter, group_id)) {
        return false;
    }

    xxx::Singleton<AlarmManager>::get()->Init(std::to_string(group_id), server_name);

    // 初始化调试日志
    if (g_server_config.debug_env().d_switch()) {
        MySingleton<LogManager>::instance().Init(g_server_config.debug_env());
    }

    // 初始化入口处随机丢弃封装处理类
    xxx::Singleton<EntranceRandomDiscard>::get()->Init(g_server_config);

    return true;
}

bool InitPb() {
    // 初始化YY TO PB封装类, 需要放置在开头, 因为后面的初始化需要判断这个选择.
    xxx::Singleton<conversion_event::ConversionEvent>::get()->SetEnable(true);
    // 数据库
    MySQLHelper::PbInit(g_server_config.xxx_pb_db());

    // 初始化: 异步消息缓存
    // @2023/05/30
    // 不使用服务名和端口号作为缓存文件名称前缀的原因：
    // 当需要临时修改服务名或者端口号时，之前缓存的数据就不会被处理！
    string ident("fcache");
    if (!(xxx::Singleton<AsyncMsgCache>::get()->Init(
            g_server_config.yy_to_pb().cache().mem_timeout(), g_server_config.yy_to_pb().cache().max_mem_mb(),
            g_server_config.yy_to_pb().cache().file_dir(), ident, g_server_config.yy_to_pb().cache().max_file_size_mb(),
            g_server_config.yy_to_pb().cache().read_batch_size(), g_server_config.yy_to_pb().cache().max_qps_limit(),
            g_server_config.yy_to_pb().cache().wait_be_callback_when_dump(),
            g_server_config.yy_to_pb().cache().write_memory_threshold(),
            g_server_config.yy_to_pb().cache().store_size()))) {
        LOG(ERROR) << "Failed to Init AsyncMsgCache.";
        return false;
    }

    // 初始化: BE客户端
    if (!(xxx::Singleton<BeClient>::get()->InitOnce(
            g_server_config.yy_to_pb().be().timeout_ms(), g_server_config.yy_to_pb().be().connect_timeout_ms(),
            g_server_config.yy_to_pb().be().max_retry(), g_server_config.yy_to_pb().be().be_service_url(),
            g_server_config.yy_to_pb().be().load_balancer_name()))) {
        LOG(ERROR) << "Failed to Init BeClient.";
        return false;
    }

    // 初始化: bvar统计器
    if (!(xxx::Singleton<PbBvarRequestRecorder>::get()->init("Pb_BvarRequestRecorder"))) {
        LOG(ERROR) << "Failed to Init Pb_BvarRequestRecorder.";
        return false;
    }

    // 启动: 内存缓存超时消息重传线程
    xxx::Singleton<MsgReissueThread>::get()->Start();
    // 启动: 文件缓存消息重传线程
    xxx::Singleton<FileCacheReissueThread>::get()->Start();
    // 初始化并启动: 文件缓存读指针定期存盘线程.
    xxx::Singleton<DumpReadPtrThread>::get()->Init(g_server_config.yy_to_pb().cache().dump_read_ptr_interval());
    xxx::Singleton<DumpReadPtrThread>::get()->Start();

    // 初始化并启动: 动态速度控制线程
    xxx::Singleton<DynamicSpeedManager>::get()->Init(g_server_config.yy_to_pb().cache().min_qps_limit(),
                                                      g_server_config.yy_to_pb().cache().max_qps_limit());
    xxx::Singleton<DynamicSpeedManager>::get()->Start();

    return true;
}

void StopPb() {
    // 停止: 动态速度控制线程
    xxx::Singleton<DynamicSpeedManager>::get()->Stop();

    // 停止: 内存缓存超时消息重传线程
    xxx::Singleton<MsgReissueThread>::get()->Stop();

    // 停止: 文件缓存消息重传线程
    xxx::Singleton<FileCacheReissueThread>::get()->Stop();

    // 停止: 文件缓存读指针定期存盘线程.
    xxx::Singleton<DumpReadPtrThread>::get()->Stop();

    // 停止：异步消息缓存
    xxx::Singleton<AsyncMsgCache>::get()->Quit();
}

bool init_redis_service(const std::string &consul_agent_addr, const xxx::pb3::RedisConnectConf &conf) {
    // 服务发现
    if (!(consul_agent_addr.empty())) {  // 为空表示不启用
        google::SetCommandLineOption("consul_agent_addr", consul_agent_addr.c_str());
    }

    xxx::RedisClient::RedisOption opt(conf.hosts(), conf.passwd(), conf.timeout_ms(), conf.db_index(),
                                       conf.max_retry());
    if (!xxx::RedisManager::get()->register_instance(conf.name(), opt)) {
        LOG(ERROR) << "init redis failed: " << conf.DebugString();
        return false;
    }
    return true;
}
