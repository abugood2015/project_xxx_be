// Author: Meng

#include "log_thread.h"

namespace debug_log {

void LogThread::Entry() {
    try {
        while (b_running_) {
            DebugItem *p_item;
            bool bret = queue_.pop(p_item);

            if (bret) {
                HandleItem(p_item);
                // 避免调试信息一直有写入而没有处理idle和刷新的操作!
                int64_t det = butil::gettimeofday_ms() - last_handle_empty_ts_;
                if (det > MySingleton<global::Global>::instance().DebugEnvFlushInterval()) {
                    HandleEmpty();
                }
            } else {  // 空
                HandleEmpty();
                boost::this_thread::sleep_for(boost::chrono::milliseconds(
                    MySingleton<global::Global>::instance().DebugEnvSleepMsWhenQueueEmpty()));
            }
        }
    } catch (boost::thread_interrupted &) {
        LOG(INFO) << "Interrupt LogThread. tid=" << tid_;
    }

    LOG(INFO) << "LogThread Exit! tid=" << tid_;
}
////////////////////////////////////////////////////////////////////////////////
void LogThread::HandleItem(DebugItem *p_item) {
    int uri = p_item->uri;
    if (log_file_dict_.end() == log_file_dict_.find(uri)) {
        log_file_dict_.insert(std::pair<int, std::shared_ptr<LogFile>>(
            uri, std::make_shared<LogFile>(uri, p_item->app_id, p_item->name, p_reserved_buf_)));
    }
    std::shared_ptr<LogFile> p_log_file = log_file_dict_[uri];

    // 写入
    p_log_file->Write(p_item);
    // 滚动处理
    if (p_log_file->FileSize() > MySingleton<global::Global>::instance().DebugEnvLogFileTruncateThreshold()) {
        p_log_file->Truncate();
    }
}

void LogThread::HandleEmpty() {
    // 刷新磁盘的处理
    HandleFlush();

    // Idle文件的处理
    HandleIdle();

    // 更新时间戳
    last_handle_empty_ts_ = butil::gettimeofday_ms();
}

void LogThread::HandleFlush() {
    // 遍历每个当前open的日志文件
    for (auto iter = log_file_dict_.begin(); log_file_dict_.end() != iter; ++iter) {
        // 上次刷盘的时间戳
        int64_t last_flush_ts = iter->second->LastFlushTs();
        // 超过配置的间隔就要刷盘了
        int64_t det = butil::gettimeofday_ms() - last_flush_ts;
        if (det > MySingleton<global::Global>::instance().DebugEnvFlushInterval()) {
            iter->second->Flush();
        }
    }
}

void LogThread::HandleIdle() {
    // 遍历每个当前open的日志文件
    for (auto iter = log_file_dict_.begin(); log_file_dict_.end() != iter;) {
        // 上次写入的时间戳
        int64_t last_write_ts = iter->second->LastWriteTs();
        // 超过配置的阈值就要关闭文件了
        int64_t det = butil::gettimeofday_ms() - last_write_ts;
        if (det > MySingleton<global::Global>::instance().DebugEnvIdleThreshold()) {
            iter->second->Close();
            // 同时, 也必须在内存集合中删除!
            // 擦除后再移动迭代器, 所以后++获取下一个元素的位置.
            log_file_dict_.erase(iter++);
        } else {
            iter++;
        }
    }
}

}  // namespace debug_log
