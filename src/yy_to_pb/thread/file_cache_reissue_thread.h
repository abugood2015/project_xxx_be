// Author: LarryMeng, User, User, User.
#pragma once
#include <xxx/singleton.h>

#include "thread_base.h"
#include "cache/async_msg_cache.h"

/**
 * 文件缓存消息重传线程
 */
class FileCacheReissueThread : public ThreadBase {
 public:
    // 构造函数
    FileCacheReissueThread() : ThreadBase("FileCacheReissueThread") {
        interval_ = 1000;
        delay_    = 1000;
    }

 protected:
    /**
     * @brief 具体的处理逻辑
     *
     * @param `b_first` 是否第一次加载
     */
    void HandleImpl(bool b_first) override {
        // 发送文件存储的消息，速度由async_msg_cache控制
        while (b_running_) {
            if (!xxx::Singleton<AsyncMsgCache>::get()->SendBackupMsg()) break;
        }
        // 重新进行qps计数
        xxx::Singleton<AsyncMsgCache>::get()->ReLoadQps();
    }
};

