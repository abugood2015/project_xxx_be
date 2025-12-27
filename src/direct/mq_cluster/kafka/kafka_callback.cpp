// Author: Larry Meng/UserLi

#include "kafka_callback.h"

namespace mq_cluster {

void KafkaCallback::dr_cb(RdKafka::Message &message) {
    // 离开本函数(作用域)自动析构
    std::unique_ptr<MqCallbackOpaque> un_opaque(reinterpret_cast<MqCallbackOpaque *>(message.msg_opaque()));
    if (!un_opaque) {
        return;
    }

    // 成功投递到Kafka
    if (RdKafka::ERR_NO_ERROR == message.err()) {
        SuccCallBack(un_opaque->p_job, un_opaque.get());
    } else {  // 投递失败
        FailedCallBack(un_opaque->p_job, un_opaque.get(), message.errstr());
    }
}

}  // namespace mq_cluster
