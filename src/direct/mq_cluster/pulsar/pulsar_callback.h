// Author: Larry Meng/UserLi
#pragma once

#include <pulsar/Client.h>
#include <pulsar/ClientConfiguration.h>

#include <memory>

#include "mq_cluster/mq_callback_base.h"

namespace mq_cluster {

/**
 * Pulsar的消息回调器
 */
class PulsarCallback : public MqCallbackBase {
 public:
    // 继承构造
    using MqCallbackBase::MqCallbackBase;

    /**
     * @brief Pulsar的回调函数
     *
     * @param `result`     回调的结果, 用于标识成功与否.
     * @param `msg_id`
     * @param `msg_opaque` 回调的参数, 在producer的sendAsync()函数中传入.
     */
    void Callback(pulsar::Result result, const pulsar::MessageId& msg_id, MqCallbackOpaque* msg_opaque);
};

}  // namespace mq_cluster
