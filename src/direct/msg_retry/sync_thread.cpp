#include "sync_thread.h"

namespace msg_retry {
void SyncThread::Init(logutil::SyncFile *sync) { _sync = sync; }

void SyncThread::Run() { _sync->run(); }
}  // namespace msg_retry
