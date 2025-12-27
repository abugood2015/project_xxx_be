// Author: LarryMeng/UserLi

#include "mq_handler_base.h"
#include "kafka/kafka_callback.h"
#include "pulsar/pulsar_callback.h"

namespace mq_cluster {

MqHandlerBase::MqHandlerBase(int cluster_id, bool b_normal, bool b_send, bool b_pulsar)
    : b_running_(true)
    , kClusterId(cluster_id)
    , bNormalCall(b_normal)
    , bRetrySend(b_send)
    , bPulsar(b_pulsar)
    , b_need_waiting_callback_(true)
    , kafka_client_(cluster_id)
    , pulsar_client_(cluster_id) {}

MqHandlerBase::~MqHandlerBase() {
    //
}

bool MqHandlerBase::InitHandlerBase(const string &brokers, const xxx::pb3::xxxHttpBackendConf &cfg,
                                    logutil::WalManager *p_wal_manager, msg_retry::MsgBuffer *p_buffer,
                                    msg_retry::SetManager *p_set_manager, DynamicSpeedController *p_dynamic_sp) {
    p_wal_manager_ = p_wal_manager;
    p_msg_buffer_  = p_buffer;
    p_set_manager_ = p_set_manager;
    p_dynamic_sp_  = p_dynamic_sp;

    brokers_ = brokers;
    conf_    = cfg.direct_conf();

    // 回复上游无需等待回调的kafka/pulsar集群id集合
    for (int idx = 0; idx < conf_.not_waiting_callback_cluster_id_set_size(); ++idx) {
        if (kClusterId == conf_.not_waiting_callback_cluster_id_set(idx)) {
            b_need_waiting_callback_ = false;
            LOG(INFO) << "not need waiting kafka/pulsar callback when async-resp: " << kClusterId;
        }
    }

    // 回调对象的创建与初始化
    p_kafka_callback_  = new KafkaCallback(kClusterId, bNormalCall, bRetrySend, bPulsar);
    p_pulsar_callback_ = new PulsarCallback(kClusterId, bNormalCall, bRetrySend, bPulsar);
    p_kafka_callback_->InitCallbackBase(p_wal_manager, p_buffer, p_set_manager, p_dynamic_sp);
    p_pulsar_callback_->InitCallbackBase(p_wal_manager, p_buffer, p_set_manager, p_dynamic_sp);

    // Kafka集群
    if (!bPulsar) {
        // 初始化Kafka集群客户端
        if (!kafka_client_.Init(brokers, p_kafka_callback_, cfg.kafka_conf().queue_buffering_max_ms(),
                                cfg.kafka_conf().batch_num_messages(), cfg.kafka_conf().required_acks(),
                                cfg.kafka_conf().message_timeout())) {
            LOG(ERROR) << "failed to init kafka-client! cluster-id=" << kClusterId;
            return false;
        }
    } else {  // Pulsar集群
        // 初始化Pulsar集群客户端
        if (!pulsar_client_.Init(brokers, cfg, p_pulsar_callback_)) {
            LOG(ERROR) << "failed to init pulsar-client! cluster-id=" << kClusterId;
            return false;
        }
        if (bNormalCall) {
            pulsar_client_.SetDynamicSp(p_dynamic_sp_);
        }
    }
    InitImpl();

    return true;
}

void MqHandlerBase::InitCallbackBase(logutil::WalManager *p_wal_manager, msg_retry::MsgBuffer *p_buffer,
                                     msg_retry::SetManager *p_set_manager, DynamicSpeedController *p_dynamic_sp) {
    p_wal_manager_ = p_wal_manager;
    p_msg_buffer_  = p_buffer;
    p_set_manager_ = p_set_manager;
    p_dynamic_sp_  = p_dynamic_sp;

    InitImpl();
}
////////////////////////////////////////////////////////////////////////////////
void MqHandlerBase::SendToKafkaImpl(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item) {
    bool b_success = false;
    // 默认重试, 以适用满足没有配额的情况.
    KafkaResponeAction ret_action = KAFKA_ACTION_WAIT_QUOTA;

    // 回调器指针, 在回调处理函数释放资源.
    MqCallbackOpaque *opaque = new MqCallbackOpaque(p_job, p_item);

    // 发送失败时是否mq集群自身原因
    bool b_cluster_unavailed;

    do {
        // 检查当前发送是否还有配额
        if (IsWithinQuota()) {
            // 然后直接调用（非阻塞）librdkafka的produce函数立即返回
            ret_action = kafka_client_.SendEvent(p_item->topic(), const_cast<char *>(p_item->payload().c_str()),
                                                 p_item->payload().size(), opaque, &b_cluster_unavailed);
        }

        switch (ret_action) {
            case KAFKA_ACTION_SUCCESS:  // 成功
                b_success = true;
                break;

            case KAFKA_ACTION_WAIT_QUOTA:  // 没有配额, 需要重试.
                boost::this_thread::sleep_for(boost::chrono::milliseconds(kSleepMsWhenQuotaEmpey));
                break;

            case KAFKA_ACTION_RETRY_ERROR:  // 落盘重试
                LOG(INFO) << "kafka-id=" << kClusterId << " KAFKA_ACTION_RETRY_ERROR: topic=" << p_item->topic()
                          << " size=" << p_item->payload().size();
                // 重试处理
                RetryProcess(p_job, p_item);
                break;

            case KAFKA_ACTION_NOTRETRY_ERROR:  // 不可重试错误,直接发送异常topic
                LOG(INFO) << "kafka-id=" << kClusterId << " KAFKA_ACTION_NOTRETRY_ERROR: topic=" << p_item->topic();
                // 不重试处理
                DoNotRetryProcess(p_job, p_item, ExceptionClient::kExceptionReasonOfKafkaNotRetryError);
                break;
        }
    } while (ret_action == KAFKA_ACTION_WAIT_QUOTA && b_running_);

    // 发送失败则计数并清理opaque对象
    if (!b_success) {
        if (b_cluster_unavailed) {
            p_dynamic_sp_->AddSendFail();
        }
        delete opaque;
    } else {  // 成功, opaque对象由callback使用和清理.
        //
    }
}

void MqHandlerBase::SendToPulsarImpl(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item) {
    bool b_success = false;
    // 默认重试, 以适用满足没有配额的情况.
    PulsarResponeAction ret_action = PULSAR_ACTION_WAIT_QUOTA;

    // 回调器指针, 在回调处理函数释放资源.
    MqCallbackOpaque *opaque = new MqCallbackOpaque(p_job, p_item);

    // 发送失败时是否mq集群自身原因
    bool b_cluster_unavailed;

    do {
        // 检查当前发送是否还有配额
        if (IsWithinQuota()) {
            // 然后直接调用（非阻塞）pulsar的produce函数立即返回
            ret_action = pulsar_client_.SendEvent(p_item->topic(), p_item->app_id(),
                                                  const_cast<char *>(p_item->payload().c_str()),
                                                  p_item->payload().size(), opaque, &b_cluster_unavailed);
        }

        switch (ret_action) {
            case PULSAR_ACTION_SUCCESS:  // 成功
                b_success = true;
                break;

            case PULSAR_ACTION_WAIT_QUOTA:  // 没有配额, 需要重试.
                boost::this_thread::sleep_for(boost::chrono::milliseconds(kSleepMsWhenQuotaEmpey));
                break;

            case PULSAR_ACTION_RETRY_ERROR:  // 网络原因失败, 没有注册回调函数, 需要重试
                LOG(INFO) << "pulsar-id=" << kClusterId << " PULSAR_ACTION_RETRY_ERROR: topic=" << p_item->topic()
                          << " size=" << p_item->payload().size();
                // 重试处理
                RetryProcess(p_job, p_item);
                break;

            case PULSAR_ACTION_NOTRETRY_ERROR:  // 各种原因创建producer失败, 没有注册回调函数, 重试没有意义.
                LOG(INFO) << "pulsar-id=" << kClusterId << " PULSAR_ACTION_NOTRETRY_ERROR: topic=" << p_item->topic();
                // 不重试处理
                DoNotRetryProcess(p_job, p_item, ExceptionClient::kExceptionReasonOfPulsarNotRetryError);
                break;

            case PULSAR_ACTION_APP_NOT_EXIST:  // 构造pulsar完整topic时发现app_id不存在!
                LOG(INFO) << "pulsar-id=" << kClusterId << " app not-existed: app_id=" << p_item->app_id()
                          << " topic=" << p_item->topic() << " size=" << p_item->payload().size();
                // 不重试处理
                DoNotRetryProcess(p_job, p_item, ExceptionClient::kExceptionReasonOfAppIdNotExisted);
                break;
        }
    } while (ret_action == PULSAR_ACTION_WAIT_QUOTA && b_running_);

    // 发送失败则计数并清理opaque对象
    if (!b_success) {
        if (b_cluster_unavailed) {
            p_dynamic_sp_->AddSendFail();
        }
        delete opaque;
    } else {  // 成功, opaque对象由callback使用和清理.
        //
    }
}

void MqHandlerBase::RetryProcess(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item) {
    // 正常发送线程
    if (bNormalCall) {
        // 数据写入失败WAL文件
        bool b_succed = SaveToDisk(p_item);
        // 异步回复
        ResponseAsync(p_job, b_succed);
    } else {
        // 注意：重传发送线程与重传重试线程的失败发送都需要设置数据项状态为失败！
        p_set_manager_->MarkFailed(p_item);
    }
}

void MqHandlerBase::DoNotRetryProcess(std::shared_ptr<AsyncJob> p_job, std::shared_ptr<xxx::logutil::WalItem> p_item,
                                      std::string reason) {
    // 正常发送线程
    if (bNormalCall) {
        // 异步回复
        ResponseAsync(p_job, true);
    } else {  // 重传发送与重传重试线程: 从待处理集合中删除
        p_set_manager_->Delete(p_item);
    }

    // 发往异常数据收集topic
    xxx::Singleton<ExceptionClient>::get()->CollectException(p_item->topic(), p_item->payload(), reason, kClusterId);
}

bool MqHandlerBase::SaveToDisk(std::shared_ptr<xxx::logutil::WalItem> p_item) {
    // 数据写入失败WAL文件
    logutil::Status ret = p_wal_manager_->AddItem(*p_item);
    if (!ret.ok()) {  // 存盘失败
        LOG(ERROR) << "FailedWALManager AddItem failed! cluster-id=" << kClusterId << " topic=" << p_item->topic()
                   << " payload-size=" << p_item->payload().size();

        // 发往异常数据收集
        xxx::Singleton<ExceptionClient>::get()->CollectException(
            p_item->topic(), p_item->payload(), ExceptionClient::kExceptionReasonOfWriteDiskFailed, kClusterId);
        return false;
    }
    return true;
}

}  // namespace mq_cluster
