// Author: Larry Meng/UserLi

#include "mq_cluster.h"
#include <sys/types.h>
#include <cstdint>

namespace mq_cluster {
bool MqCluster::b_disk_cubefs_both_switch;
////////////////////////////////////////////////////////////////////////////////
MqCluster::MqCluster(int cluster_id, bool b_pulsar, const string &cluser_name,
                     const xxx::pb3::xxxHttpBackendConf &cfg)
    : MqHandlerBase(cluster_id, true, false, b_pulsar)
    , b_slaved_(false)
    , kClusterName(cluser_name)
    , kLagValueFilename("lag.txt")
    , wal_manager_(true, cluster_id)
    , set_manager_(cluster_id)
    , retry_read_thread_(cluster_id)
    , retry_send_thread_(cluster_id, b_pulsar)
    , retry_try_thread_(cluster_id, b_pulsar)
    , sync_thread_(cluster_id)
    , poll_thread_(cluster_id, this, &retry_send_thread_, &retry_try_thread_)
    , dynamic_sp_(cluster_id, cfg.direct_conf().dynamic_speed_interval(), cluser_name)
    , kFileNoDeltaAlertThreshold(kFileNoDeltaAlertDefaultThreshold) {}

MqCluster::~MqCluster() {}

bool MqCluster::Init(const string &brokers, const xxx::pb3::xxxHttpBackendConf &cfg, bool b_slaved) {
    sync_file_.Init(LogCB);
    b_slaved_ = b_slaved;

    // 每个集群独立的存盘目录
    if (b_slaved_) {  // 副集群Cluster对象
        b_ready_    = false;
        final_path_ = ConstructFinalPath(cfg.direct_conf().cubefs_failed_dir_path());
    } else {  // 主集群Cluster对象
        b_ready_    = true;
        final_path_ = ConstructFinalPath(cfg.direct_conf().failed_dir_path());
    }

    if (0 != cfg.direct_conf().fileno_delta_alert_threshold()) {
        const_cast<uint32_t &>(kFileNoDeltaAlertThreshold) = cfg.direct_conf().fileno_delta_alert_threshold();
    }
    LOG(INFO) << "cluster_id=" << kClusterId << " slaved=" << b_slaved
              << " kFileNoDeltaAlertThreshold=" << kFileNoDeltaAlertThreshold;

    // 待处理集合和失败WAL文件的初始化
    std::vector<uint64_t> ptr_vec;
    set_manager_.Init(final_path_, &ptr_vec, b_slaved);
    uint64_t last_read_ptr = set_manager_.GetBufferLastReadOffset();
    uint32_t max_fileno    = 0;
    wal_manager_.Init(final_path_, last_read_ptr, LogCB, &sync_file_, &max_fileno);
    set_manager_.InitData(ptr_vec, &wal_manager_);
    {
        logutil::FilePtr fp = logutil::FromPtr(last_read_ptr);
        std::stringstream ss;
        ss << "cluster-id=" << kClusterId << " slaved=" << b_slaved << " last_read_ptr=" << last_read_ptr << "("
           << fp.fileno << ":" << fp.offset << ") max_fileno=" << max_fileno;
        LOG(INFO) << ss.str();
        {
            time_t now = time(NULL);
            struct tm time_struct;
            struct tm *pt = localtime_r(&now, &time_struct);
            printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
                   pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, ss.str().c_str());
            fflush(stdout);
        }
        uint32_t fileno_delta = max_fileno - fp.fileno;
        if (fileno_delta > kFileNoDeltaAlertThreshold) {
            MySingleton<WechatQunRobot>::instance().SendImportantAlarm("FileNoDeltaAlert", ss.str());
        }
    }

    // 动态速度控制线程的初始化
    if (!dynamic_sp_.Init(cfg, b_slaved, &wal_manager_)) {
        LOG(ERROR) << "cluster-id=" << kClusterId << " slaved=" << b_slaved << " Init dynamic_speed_controller failed!";
        return false;
    }

    // 重传读取线程的初始化
    retry_read_thread_.Init(&msg_buffer_, &wal_manager_);
    // 重传发送线程的初始化
    if (!retry_send_thread_.InitHandlerBase(brokers, cfg, &wal_manager_, &msg_buffer_, &set_manager_, &dynamic_sp_)) {
        LOG(ERROR) << "cluster-id=" << kClusterId << " slaved=" << b_slaved << " Init retry-send-thread failed!";
        return false;
    }
    // 重传重试线程的初始化
    if (!retry_try_thread_.InitHandlerBase(brokers, cfg, &wal_manager_, &msg_buffer_, &set_manager_, &dynamic_sp_)) {
        LOG(ERROR) << "cluster-id=" << kClusterId << " slaved=" << b_slaved << " Init retry-try-thread failed!";
        return false;
    }
    if (b_slaved_) {
        retry_try_thread_.SetSlaved();
    }
    // WAL文件读写同步线程的初始化
    sync_thread_.Init(&sync_file_);

    // 初始化处理器基类
    if (!InitHandlerBase(brokers, cfg, &wal_manager_, &msg_buffer_, &set_manager_, &dynamic_sp_)) {
        LOG(ERROR) << "cluster-id=" << kClusterId << " slaved=" << b_slaved << " InitHandlerBase failed!";
        return false;
    }
    retry_read_thread_.SetKafkaClient(KafkaClient());

    LOG(INFO) << "MqCluster Init: cluster_id=" << kClusterId << " slaved=" << b_slaved << " pulsar=" << bPulsar
              << " brokers=" << brokers;
    return true;
}

void MqCluster::Start() {
    // 重传读取线程的启动
    retry_read_thread_.Start();
    // 重传发送线程的启动
    retry_send_thread_.Start();
    // 重传重试线程的启动
    retry_try_thread_.Start();
    // WAL文件读写同步线程的启动
    sync_thread_.Start();
    // poll线程的启动
    if (!bPulsar) {
        poll_thread_.Start();
    }
    // 动态速度控制线程的启动
    dynamic_sp_.Start();
}

void MqCluster::Stop() {
    b_running_ = false;

    // 重传读取线程的停止
    retry_read_thread_.Stop();
    // 重传发送线程的停止
    retry_send_thread_.Stop();
    // 重传重试线程的停止
    retry_try_thread_.Stop();
    // WAL文件读写同步线程的停止
    sync_thread_.Stop();
    // poll线程的停止
    if (!bPulsar) {
        poll_thread_.Stop();
    }
    // 动态速度控制线程的停止
    dynamic_sp_.Stop();

    // 驱动内部缓存的消息发送到kafka/pulsar.
    Flush();
    // 待处理集合的存盘
    p_set_manager_->DumpSet();
}

void MqCluster::Send(std::shared_ptr<AsyncJob> p_job, int pos) {
    std::shared_ptr<xxx::logutil::WalItem> p_input = p_job->send_logs[pos];

    // 发往Pulsar集群
    if (bPulsar) {
        NormalThreadSendToPulsar(p_job, p_input);
    } else {
        NormalThreadSendToKafka(p_job, p_input);
    }
}
////////////////////////////////////////////////////////////////////////////////
bool MqCluster::JudgeAndStartSlaveCluster(std::shared_ptr<MqCluster> &p_slave) {
    // 条件：
    // 1）mq集群不可用。
    // 2）本地磁盘可用空间不足。
    if (!(p_dynamic_sp_->ClusterAvailable())) {
        boost::filesystem::space_info si = boost::filesystem::space(conf_.failed_dir_path());
        uint64_t threshold               = conf_.start_slave_cluster_disk_free_threshold() * 1048576;
        if (si.available < threshold) {
            bool b_inited = true;
            // 如果副集群Cluster对象指针为空，则先创建并启动。
            if (!p_slave) {
                // 创建副集群Cluster对象并初始化
                p_slave  = std::make_shared<MqCluster>(kClusterId, bPulsar, kClusterName,
                                                      MySingleton<global::Global>::instance().Conf());
                b_inited = p_slave->Init(brokers_, MySingleton<global::Global>::instance().Conf(), true);
                if (b_inited) {
                    // 启动副集群Cluster对象的内部线程
                    p_slave->Start();
                    LOG(INFO) << "=====> start slave-cluster: cluster-id=" << kClusterId;
                } else {
                    p_slave.reset();
                    p_slave = nullptr;
                    LOG(INFO) << "=====> init slaved cluster failed! cluster_id=" << kClusterId;
                    MySingleton<WechatQunRobot>::instance().SendImportantAlarm(
                        "JudgeAndStartSlaveCluster",
                        string("init slaved cluster failed! cluster_id=") + std::to_string(kClusterId));
                }
            }
            // 设置主集群Cluster对象不可用
            if (this->Ready() && b_inited) {
                this->SetReady(false);
                LOG(INFO) << "=====> set master-cluster unready: cluster_id=" << kClusterId
                          << " local_available_disk=" << si.available << "B(" << Utils::HumanSize(si.available) << ")"
                          << " threshold=" << threshold << "B(" << Utils::HumanSize(threshold) << ")";
                return true;
            }
        }
    }
    return false;
}

bool MqCluster::JudgeAndRestoreMasterCluster() {
    // 条件：
    // 1）主集群Cluster对象不可用。
    // 2）本地磁盘可用空间足够。
    if (!(this->Ready())) {
        boost::filesystem::space_info si = boost::filesystem::space(conf_.failed_dir_path());
        uint64_t threshold               = conf_.restore_master_cluster_disk_free_threshold() * 1048576;
        if (si.available > threshold) {
            // 设置主集群Cluster对象可用
            this->SetReady(true);
            LOG(INFO) << "=====> restore master-cluster: cluster-id=" << kClusterId
                      << " local_available_disk=" << si.available << "B(" << Utils::HumanSize(si.available) << ")"
                      << " threshold=" << threshold << "B(" << Utils::HumanSize(threshold) << ")";
            return true;
        }
    }
    return false;
}

bool MqCluster::JudgeAndStopSlaveCluster(std::shared_ptr<MqCluster> &p_slave) {
    // 条件：
    // 1）mq集群可用。
    // 2）副集群Cluster对象指针不为空。
    // 3）副集群Cluster对象无Lag。
    // 4）主集群Cluster对象可用。
    // 5）本地磁盘空间足够。
    if (p_dynamic_sp_->ClusterAvailable() && p_slave && this->Ready()) {
        boost::filesystem::space_info si = boost::filesystem::space(conf_.failed_dir_path());
        uint64_t threshold               = conf_.stop_slave_cluster_disk_free_threshold() * 1048576;
        uint64_t lag                     = p_slave->WRLag();
        if (0ul == lag) {
            if (si.available > threshold) {
                // 停止副集群Cluster对象的内部线程
                p_slave->Stop();
                LOG(INFO) << "=====> stop slave-cluster: cluster-id=" << kClusterId
                          << " local_available_disk=" << si.available << "B(" << Utils::HumanSize(si.available) << ")"
                          << " threshold=" << threshold << "B(" << Utils::HumanSize(threshold) << ")";
                // 释放副集群Cluster对象占用资源
                p_slave.reset();
                p_slave = nullptr;
                return true;
            }
        } else {
            LOG(INFO) << "=====> slave-cluster-lag=" << lag << "B(" << Utils::HumanSize(lag)
                      << ") cluster-id=" << kClusterId << " local_available_disk=" << si.available << "B("
                      << Utils::HumanSize(si.available) << ")"
                      << " threshold=" << threshold << "B(" << Utils::HumanSize(threshold) << ")";
        }
    }

    return false;
}

void MqCluster::SaveLag(uint64_t lag) {
    // 注意：调用本函数的对象是master不是slave，所以不应该使用 final_path_！
    string cubefs_data_path = ConstructFinalPathImpl(conf_.cubefs_failed_dir_path());

    // 先判断目录是否存在
    if (!(boost::filesystem::exists(cubefs_data_path))) {
        // 目录不存在，不必存盘。
        return;
    }

    string full_filename = cubefs_data_path + "/" + kLagValueFilename;
    FILE *fp             = fopen(full_filename.c_str(), "w");
    if (!fp) {
        LOG(ERROR) << "failed to open for write-lag: " << full_filename;
    } else {
        fprintf(fp, "%lu\n", lag);
        fclose(fp);
        LOG(INFO) << "=====> save_lag=" << lag << "B(" << Utils::HumanSize(lag) << ") cluster_id=" << kClusterId;
    }
}

bool MqCluster::JudgeStartSlaveClusterAtBoot(std::shared_ptr<MqCluster> &p_slave) {
    // 判断
    bool bret = JudgeStartSlaveClusterAtBootImpl();
    if (!bret) {  // 不必启动
        return false;
    }

    // 创建副集群Cluster对象并初始化
    p_slave =
        std::make_shared<MqCluster>(kClusterId, bPulsar, kClusterName, MySingleton<global::Global>::instance().Conf());
    bool b_inited = p_slave->Init(brokers_, MySingleton<global::Global>::instance().Conf(), true);
    if (b_inited) {
        // 启动副集群Cluster对象的内部线程
        p_slave->Start();
        LOG(INFO) << "=====> at-boot start slave-cluster: cluster-id=" << kClusterId;
    } else {
        p_slave.reset();
        p_slave = nullptr;
        LOG(INFO) << "=====> at-boot init slaved cluster failed! cluster_id=" << kClusterId;
        MySingleton<WechatQunRobot>::instance().SendImportantAlarm(
            "JudgeAndStartSlaveCluster",
            string("at-boot init slaved cluster failed! cluster_id=") + std::to_string(kClusterId));
    }

    return b_inited;
}
////////////////////////////////////////////////////////////////////////////////
bool MqCluster::JudgeStartSlaveClusterAtBootImpl() {
    // 注意：调用本函数的对象是master不是slave，所以不应该使用 final_path_！
    string cubefs_data_path = ConstructFinalPathImpl(conf_.cubefs_failed_dir_path());

    // 先判断目录是否存在
    if (!(boost::filesystem::exists(cubefs_data_path))) {
        // 目录不存在，不必启动。
        return false;
    }

    // 再判断lag值存盘文件是否存在
    string full_filename = cubefs_data_path + "/" + kLagValueFilename;
    if (!boost::filesystem::exists(full_filename)) {
        LOG(INFO) << "=====> cluster_id=" << kClusterId << " cubefs_lag_filename=" << full_filename
                  << " not exist, so should start slave cluster.";
        // 不存在，为了保险起见，还是启动吧。
        return true;
    }

    // 再判断是否为0
    FILE *fp = fopen(full_filename.c_str(), "r");
    if (!fp) {
        LOG(ERROR) << "cluster_id=" << kClusterId << " failed to open for read-lag: " << full_filename;
    } else {
        char sz_buf[100];
        if (NULL != fgets(sz_buf, sizeof(sz_buf), fp)) {
            if (sz_buf[strlen(sz_buf) - 1] == '\n') {
                sz_buf[strlen(sz_buf) - 1] = '\0';
            }
            uint64_t lag = strtoull(sz_buf, NULL, 10);
            if (0 == lag) {  // lag明确为0，不必启动。
                LOG(INFO) << "=====> cluster_id=" << kClusterId << " cubefs_lag=0, so not need to start slave cluster.";
                return false;
            } else {
                LOG(INFO) << "=====> cluster_id=" << kClusterId << " cubefs_lag>0, so need to start slave cluster.";
                return true;
            }
        } else {
            LOG(ERROR) << "cluster_id=" << kClusterId << " failed to read-lag: " << full_filename;
        }
        fclose(fp);
    }
    // 其它情况，为了保险起见，启动。
    LOG(INFO) << "=====> cluster_id=" << kClusterId << " other situation, so should start slave cluster.";
    return true;
}

string MqCluster::ConstructFinalPath(const string &path) {
    string final_path = ConstructFinalPathImpl(path);

    // 不存在则创建
    if (!(boost::filesystem::exists(final_path))) {
        boost::filesystem::create_directories(final_path);
    }

    return final_path;
}

string MqCluster::ConstructFinalPathImpl(const string &path) {
    char sz_buf[1024];
    snprintf(sz_buf, sizeof(sz_buf), "%s", path.c_str());

    // 去掉末尾的'/'
    char *p_end = sz_buf + strlen(sz_buf) - 1;
    while ((p_end != sz_buf) && ('/' == *p_end)) {
        *p_end-- = 0x00;
    }

    // 拼接
    char sz_final[2048];
    snprintf(sz_final, sizeof(sz_final), "%s/%u", sz_buf, kClusterId);

    return sz_final;
}

}  // namespace mq_cluster
