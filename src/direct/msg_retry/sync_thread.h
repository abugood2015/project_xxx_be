#ifndef SYNC_THREAD_H_
#define SYNC_THREAD_H_

#include <string>
#include <boost/chrono.hpp>
#include <butil/threading/simple_thread.h>

#include "logutil/sync_file.h"

namespace msg_retry {

/**
 * WAL文件读写同步线程
 */
class SyncThread : public butil::SimpleThread {
 public:
    explicit SyncThread(int cluster_id)
        : butil::SimpleThread("SyncThread-" + std::to_string(cluster_id)), kClusterId(cluster_id), _sync(NULL){};
    virtual ~SyncThread(){};

    void Init(logutil::SyncFile *sync);
    void Stop() { _sync->stop(); }

 protected:
    virtual void Run();

 private:
    const int kClusterId;
    logutil::SyncFile *_sync;
};

}  // namespace msg_retry

#endif /* SYNC_THREAD_H_ */
