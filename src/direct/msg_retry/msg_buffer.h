// Author: Larry Meng
#pragma once

#include <memory>
#include <string>
#include <boost/next_prior.hpp>
#include <boost/lockfree/spsc_queue.hpp>

#include "logutil.pb.h"

#define SPSC_QUEUE_CAPACITY 10000

namespace msg_retry {

// 单生产单消费的无锁队列
class MsgBuffer {
 public:
    MsgBuffer() {}

    bool push(std::shared_ptr<xxx::logutil::WalItem> item) {
        // true, if the push operation is successful.
        return _spsc_queue.push(item);
    }

    bool pop(std::shared_ptr<xxx::logutil::WalItem> &item) {
        // true, if the pop operation is successful,
        // false, if ringbuffer was empty.
        return _spsc_queue.pop(item);
    }

 private:
    // larry: 消息指针的缓存队列
    boost::lockfree::spsc_queue<std::shared_ptr<xxx::logutil::WalItem>,
                                boost::lockfree::capacity<SPSC_QUEUE_CAPACITY>>
        _spsc_queue;
};

}  // namespace msg_retry
