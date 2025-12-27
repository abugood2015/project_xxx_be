// Author: Larry Meng/UserLi

#include "pulsar_callback.h"

namespace mq_cluster {

void PulsarCallback::Callback(pulsar::Result result, const pulsar::MessageId &msg_id, MqCallbackOpaque *msg_opaque) {
    // 离开本函数(作用域)自动析构
    std::unique_ptr<MqCallbackOpaque> un_opaque(msg_opaque);
    if (!un_opaque) {
        return;
    }

    // 成功投递到pulsar
    if (pulsar::ResultOk == result) {
        SuccCallBack(un_opaque->p_job, un_opaque.get());
    } else {  // 投递失败
        FailedCallBack(un_opaque->p_job, un_opaque.get(), pulsar::strResult(result));
    }
}

}  // namespace mq_cluster
