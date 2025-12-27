// Author: Larry Meng/UserLi(UserLi@xxx.com)

#include "mq_cluster_manager.h"

namespace mq_cluster {

const int MQClusterManager::kDefaultKafkaClusterId  = 0;
const int MQClusterManager::kDefaultPulsarClusterId = 1;
////////////////////////////////////////////////////////////////////////////////
MQClusterManager::MQClusterManager() : b_send_cluster_by_app_id_(false) {
    //
}

MQClusterManager::~MQClusterManager() {
    //
}

bool MQClusterManager::Init(const xxx::pb3::xxxHttpBackendConf& cfg, EventCounter* p_event_counter) {
    AsyncJob::s_resp_strategy = cfg.direct_conf().resp_strategy();
    b_send_cluster_by_app_id_ = cfg.mutil_region_conf().send_cluster_by_appid_enable();
    p_event_counter_          = p_event_counter;
    //
    MqCluster::b_disk_cubefs_both_switch = cfg.direct_conf().disk_cubefs_both_switch();
    LOG(INFO) << "disk_cubefs_both_switch: " << (MqCluster::b_disk_cubefs_both_switch ? "true" : "false");

    // 初始化集群字典
    if (!InitClusterDict(cfg)) {
        LOG(ERROR) << "failed to InitClusterDict!";
        return false;
    }

    if (MqCluster::b_disk_cubefs_both_switch) {
        cubefs_asst_thread_.Init(cfg.direct_conf().assistant_check_interval(), &cluster_dict_, &slave_cluster_dict_);
    }

    return true;
}

void MQClusterManager::Start() {
    // 启动各个集群
    for (const auto& iter : cluster_dict_) {
        iter.second->Start();
    }
    if (MqCluster::b_disk_cubefs_both_switch) {
        cubefs_asst_thread_.Start();
    }
}

void MQClusterManager::Stop() {
    // 停止各个集群
    for (const auto& iter : cluster_dict_) {
        iter.second->Stop();
    }
    if (MqCluster::b_disk_cubefs_both_switch) {
        cubefs_asst_thread_.Stop();
    }
}

void MQClusterManager::Send(std::shared_ptr<AsyncJob> p_job) {
    // Topic多写表
    auto topic_dbuf = xxx::Singleton<TopicAppidDBuf>::get()->ReadBufferPtr();

    // 集群id 与 数据项下标数组 的映射
    map<uint32_t, vector<int>> cid_pos_dict;
    // 数据项在 p_job->send_logs 的当前下标
    int curr_pos = 0;
    // 计算kafka/pulsar回调的次数：每条数据每发送到一个集群就要进行一次计数。
    int callback_count = 0;
    int final_callback_count = 0;  // 这才是最终回调的次数，因为某些集群不需要等待回调就回复。

    const uint32_t kAppId = p_job->app_id;
    // 遍历每一条数据
    for (const auto& iter : p_job->send_logs) {
        const string& kTopic = iter->topic();

        // 包过大
        if (iter->payload().size() > kSingleMsgMaxSize) {
            LOG(INFO) << "topic=" << kTopic << " message size=" << iter->payload().size() << " exceeded.";
            // added @2024/05/09 by meng: 包过大纳入统计
            // 统计字段的说明：
            // 1）osize：原始包的大小
            // 2）psize：payload（很可能经过了压缩）的大小
            string stats_data = fmt::format("{{\"size\":{}}}", iter->payload().size());
            xxx::Singleton<ExceptionClient>::get()->CollectxxxProcessInnerStats(ExceptionClient::kTagLargerPackage,
                                                                                   stats_data, kAppId, 0, kTopic);
            continue;
        }

        // 查询Topic多写表
        auto search = topic_dbuf->find(kTopic);
        if (topic_dbuf->end() == search) {  // 该Topic没有配置多写
            if (b_send_cluster_by_app_id_) {  // 启用了开关（线上环境）：按业务发送到对应的消息队列集群
                // 集群不存在
                if (!JudgeClusterExist(kAppId)) {
                    LOG(WARNING) << "belonging-cluster not exit: cid=" << kAppId << " topic=" << kTopic;
                    // 统计
                    p_event_counter_->AddTopicMultiClusterLossMetrics(kTopic, iter->payload().size());
                } else {  // 集群存在
                    // 先收集到映射表
                    cid_pos_dict[kAppId].push_back(curr_pos);
                    callback_count += 1;
                    if (cluster_dict_[kAppId]->NeedWaitingCallback()) {
                        final_callback_count += 1;
                    }
                }
            } else {  // 没有开启按业务发送集群的开关（测试环境）
                      // 发送到默认kafka集群: 先收集到映射表.
                cid_pos_dict[kDefaultKafkaClusterId].push_back(curr_pos);
                callback_count += 1;
                if (cluster_dict_[kDefaultKafkaClusterId]->NeedWaitingCallback()) {
                    final_callback_count += 1;
                }

                // debug模式开启时，同时也发往默认pulsar集群。
                if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                    cid_pos_dict[kDefaultPulsarClusterId].push_back(curr_pos);
                    callback_count += 1;
                    if (cluster_dict_[kDefaultPulsarClusterId]->NeedWaitingCallback()) {
                        final_callback_count += 1;
                    }
                }
            }
        } else {  // 该Topic配置了多写
            // 遍历每一个多写的集群
            for (const auto kCid : search->second) {  // kCid表示多写的每个集群id
                // 集群不存在
                if (!JudgeClusterExist(kCid)) {
                    LOG(WARNING) << "multi-cluster not exit: cid=" << kCid << " topic=" << kTopic;
                    // 统计
                    p_event_counter_->AddTopicMultiClusterLossMetrics(kTopic, iter->payload().size());
                } else {  // 集群存在
                    // 先收集到映射表
                    cid_pos_dict[kCid].push_back(curr_pos);
                    callback_count += 1;
                    if (cluster_dict_[kCid]->NeedWaitingCallback()) {
                        final_callback_count += 1;
                    }
                }
            }
        }

        // 确保在最后
        curr_pos += 1;
    }  // for 遍历每一条数据

    // fixed @2025/01/22: 解包失败、包过大或者event_id被过滤等情况，会导致没有数据可以发送。
    // 此时应该主动回复，否则处理请求的done_guard没有被释放的个数越来越多，最终导致brpc并发数消耗殆尽：
    // E2004-2 Reached server's max_concurrency
    if (0 == callback_count) {
        AsyncJob::SetAsyncResp(p_job);
        return;
    }

    // 设置预期的回调次数
    p_job->SetExpected(final_callback_count);

    // 开始发送
    for (const auto& outer_iter : cid_pos_dict) {
        const int kClusterId = outer_iter.first;
        for (const auto& pos : outer_iter.second) {
            if (!(MqCluster::b_disk_cubefs_both_switch) || cluster_dict_[kClusterId]->Ready()) {
                cluster_dict_[kClusterId]->Send(p_job, pos);
            } else {
                slave_cluster_dict_[kClusterId]->Send(p_job, pos);
            }
        }
    }

    // 无异步回复
    if (0 == final_callback_count) {
        AsyncJob::SetAsyncResp(p_job);
    }
}
////////////////////////////////////////////////////////////////////////////////
bool MQClusterManager::InitClusterDict(const xxx::pb3::xxxHttpBackendConf& cfg) {
    ////////////////////////////////////////////////////////////////////////////
    // 初始化默认集群
    ////////////////////////////////////////////////////////////////////////////
    // 默认kafka集群
    {
        const int kId          = kDefaultKafkaClusterId;
        const string& kBrokers = cfg.kafka_conf().default_cluster_brokers();
        cluster_dict_.insert({kId, std::make_shared<MqCluster>(kId, false, "default_kafka", cfg)});
        bool bret = cluster_dict_[kId]->Init(kBrokers, cfg, false);
        if (!bret) {
            MySingleton<WechatQunRobot>::instance().SendImportantAlarm(
                "MQClusterManager", string("init cluster failed! cluster_id=") + std::to_string(kId));
            return false;
        }
        LOG(INFO) << "DefaultKafkaCluster: id=" << kId << " brokers=" << kBrokers;
        // 初始化副集群字典
        slave_cluster_dict_.insert({kId, nullptr});
    }
    // 默认pulsar集群
    if (cfg.debug_env().d_switch()) {
        const int kId          = kDefaultPulsarClusterId;
        const string& kBrokers = cfg.debug_env().default_pulsar_brokers();
        if (!kBrokers.empty()) {
            cluster_dict_.insert({kId, std::make_shared<MqCluster>(kId, true, "default_pulsar", cfg)});
            bool bret = cluster_dict_[kId]->Init(kBrokers, cfg, false);
            if (!bret) {
                MySingleton<WechatQunRobot>::instance().SendImportantAlarm(
                    "MQClusterManager", string("init cluster failed! cluster_id=") + std::to_string(kId));
                return false;
            }
            LOG(INFO) << "DefaultPulsarCluster: id=" << kId << " brokers=" << kBrokers;
            // 初始化副集群字典
            slave_cluster_dict_.insert({kId, nullptr});
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // 收集集群信息
    ////////////////////////////////////////////////////////////////////////////
    // 从数据表导入集群
    std::unordered_map<uint32_t, DBOperator::KafkaCluster> clusters;
    if (!(cfg.mutil_region_conf().mutil_kafka_cluster_table().empty())) {  // 非空才读数据库
        DBOperator dbop;
        std::ostringstream os_url;
        os_url << "tcp://" << cfg.event_db_conf().db_host() << ":" << cfg.event_db_conf().db_port();
        dbop.dbop_set_config(os_url.str().c_str(), cfg.event_db_conf().db_user().c_str(),
                             cfg.event_db_conf().db_passwd().c_str(), cfg.event_db_conf().db_name().c_str());
        // 连接数据库
        if (DBOP_FAIL == dbop.dbop_connect()) {
            LOG(ERROR) << "connect mysql failed! host=" << cfg.event_db_conf().db_host()
                       << " port=" << cfg.event_db_conf().db_port();
            return false;
        }
        dbop.GetAppidKafkaBrokers(&clusters, cfg.mutil_region_conf().mutil_kafka_cluster_table());
    }

    // 加载手动配置集群：放在最后优先级最高，因为它可以覆盖前面的集群配置。
    for (int i = 0; i < cfg.manual_conf().kafka_cluster_size(); i++) {
        DBOperator::KafkaCluster cluster;
        cluster.app_id  = cfg.manual_conf().kafka_cluster(i).app_id();
        cluster.desc    = cfg.manual_conf().kafka_cluster(i).desc();
        cluster.brokers = cfg.manual_conf().kafka_cluster(i).brokers();
        if (1 == cfg.manual_conf().kafka_cluster(i).is_pulsar()) {
            cluster.is_pulsar = true;
        }
        clusters[cluster.app_id] = cluster;

        LOG(INFO) << "Manual config cluster: id=" << cluster.app_id << " brokers=" << cluster.brokers
                  << " is_pulsar=" << cluster.is_pulsar;
    }

    ////////////////////////////////////////////////////////////////////////////
    // 创建并初始化集群
    ////////////////////////////////////////////////////////////////////////////
    for (const auto& iter : clusters) {
        const int kId              = iter.second.app_id;
        const string& kBrokers     = iter.second.brokers;
        const bool kIsPulsar       = iter.second.is_pulsar;
        const string& kClusterName = iter.second.desc;
        cluster_dict_.insert({kId, std::make_shared<MqCluster>(kId, kIsPulsar, kClusterName, cfg)});
        bool bret = cluster_dict_[kId]->Init(kBrokers, cfg, false);
        if (!bret) {
            MySingleton<WechatQunRobot>::instance().SendImportantAlarm(
                "MQClusterManager", string("init cluster failed! cluster_id=") + std::to_string(kId));
            return false;
        }
        LOG(INFO) << "MqCluster-" << kId << " init: brokers=" << kBrokers << " is_pulsar=" << kIsPulsar
                  << " name=" << kClusterName;
        // 初始化副集群字典
        slave_cluster_dict_.insert({kId, nullptr});
    }

    return true;
}

}  // namespace mq_cluster
