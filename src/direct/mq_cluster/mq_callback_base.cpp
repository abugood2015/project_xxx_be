// Author: Larry Meng/UserLi

#include "mq_callback_base.h"

namespace mq_cluster {

void MqCallbackBase::SuccCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback) {
    // 正常发送线程
    if (bNormalCall) {
        NormalThreadSuccCallBack(p_job);
    } else {  // 失败重传线程
        RetryThreadSuccCallBack(p_callback);
    }
    p_dynamic_sp_->AddSendSucc();
}

void MqCallbackBase::FailedCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback,
                                    const string &reason) {
    LOG(ERROR) << "FailedCallBack cluster=" << kClusterId << " topic=" << p_callback->p_item->topic()
               << " app_id=" << p_callback->p_item->app_id() << " noraml=" << bNormalCall << " retry=" << bRetrySend
               << " reason: " << reason;
    // 正常发送线程
    if (bNormalCall) {
        NormalThreadFailedCallBack(p_job, p_callback);
    } else {  // 失败重传线程
        RetryThreadFailedCallBack(p_callback);
    }
    p_dynamic_sp_->AddSendFail();
}
////////////////////////////////////////////////////////////////////////////////
void MqCallbackBase::NormalThreadSuccCallBack(std::shared_ptr<AsyncJob> p_job) {
    // 异步回复
    ResponseAsync(p_job, true);
}

void MqCallbackBase::NormalThreadFailedCallBack(std::shared_ptr<AsyncJob> p_job, MqCallbackOpaque *p_callback) {
    // 存盘以便重发
    bool b_succed = SaveToDisk(p_callback->p_item);
    // 异步回复
    ResponseAsync(p_job, b_succed);
}

void MqCallbackBase::RetryThreadSuccCallBack(MqCallbackOpaque *p_callback) {
    // 从待处理集合中删除
    p_set_manager_->Delete(p_callback->p_item);
}

void MqCallbackBase::RetryThreadFailedCallBack(MqCallbackOpaque *p_callback) {
    // 注意：重传发送线程与重传重试线程的失败回调都需要设置数据项状态为失败！
    p_set_manager_->MarkFailed(p_callback->p_item);
}

}  // namespace mq_cluster
