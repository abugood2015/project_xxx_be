// Author: LarryMeng, User, User, User.
#pragma once

#include <xxx/singleton.h>

#include "thread_base.h"
#include "cache/async_msg_cache.h"

/**
 * 文件缓存读指针定期存盘线程.
 */
class DumpReadPtrThread : public ThreadBase {
 public:
    // 构造函数
    DumpReadPtrThread() : ThreadBase("DumpReadPtrThread") {}

    /**
     * @brief 初始化
     *
     * @param `interval` 运行间隔, 单位毫秒.
     */
    void Init(int interval) {
        interval_ = interval;
        if (0 == interval) {
            interval_ = 500;
        }
        delay_ = 1000;
    }

 protected:
    /**
     * @brief 具体的处理逻辑
     *
     * @param `b_first` 是否第一次加载
     */
    void HandleImpl(bool b_first) override { xxx::Singleton<AsyncMsgCache>::get()->DumpReadPtr(); }
};

