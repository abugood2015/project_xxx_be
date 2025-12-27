// Author: Larry Meng

#include "logutil/sync_file.h"
#include <fcntl.h>

namespace logutil {

int SyncFile::kSleepMsBeforeSync = 500;
////////////////////////////////////////////////////////////////////////////////
SyncFile::SyncFile() : last_write_offset_(0), log_cb_(NULL), stop_(false), loop_(false) {}

SyncFile::~SyncFile() {}

void SyncFile::Init(const LogCallback &cb) { log_cb_ = cb; }

void SyncFile::update_fd(int fd) {
    // SyncFileOffset curr = sync_.load();
    // sync_.store(SyncFileOffset(fd, curr.read_offset, curr.write_offset));
    sync_.store(SyncFileOffset(fd, 0, 0));
    last_write_offset_ = 0;
}

void SyncFile::update_offset(uint32_t read_offset, uint32_t write_offset) {
    // // op1
    // SyncFileOffset curr = sync_.load();
    // if (0U == curr.read_offset) {  // 否则说明本线程正在刷磁盘当中
    //     // op2
    //     sync_.store(SyncFileOffset(sync_.load().fd, read_offset,
    //     write_offset));
    // }
    // // 说明: 在op1和op2间fd被更新了!
    // if (curr.fd != sync_.load().fd) {
    //     // 恢复为fd被更新时的状态
    //     sync_.store(SyncFileOffset(sync_.load().fd, 0, 0));
    //     // 不用通知去同步了, 因为要读的文件已经被写线程close, 读线程能看到了.
    //     return;
    // }

    // 多线程调用
    boost::mutex::scoped_lock l(mutex_);
    //  op1: 当前状态
    SyncFileOffset curr = sync_.load();
    // op2: 直接更新
    sync_.store(SyncFileOffset(sync_.load().fd, read_offset, write_offset));
    // 说明: 在op1和op2期间fd被更新了!
    if (curr.fd != sync_.load().fd) {
        // 恢复为fd被更新时的状态
        sync_.store(SyncFileOffset(sync_.load().fd, 0, 0));
        // 不用通知去同步了, 因为要读的文件已经被写线程close, 读线程能看到了.
        return;
    }

    // 通知本线程, 以免错过通知!
    l.unlock();
    cv_.notify_one();
}

void SyncFile::run() {
    loop_ = true;
    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    while (!stop_) {
        SyncFileOffset curr = sync_.load();
        // 可以同步数据了
        if (curr.read_offset > last_write_offset_) {
            // 休眠, 避免磁盘IO过高.
            std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMsBeforeSync));

            // 阻塞等待: 将对应范围内的脏页刷回磁盘，而不是整个文件的范围。
            sync_file_range(curr.fd, curr.read_offset, 0, SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER);
            last_write_offset_ = curr.write_offset;
            if (curr.fd != sync_.load().fd) {
                last_write_offset_ = 0;
            }
        } else {  // 否则说明本次读偏移已经被上次同步过了
            // 休眠, 等待通知.
            cv_.wait(l);
        }
    }
    loop_ = false;
}

void SyncFile::stop() {
    stop_       = true;
    int try_num = 0;
    while (loop_ && try_num < 100) {
        cv_.notify_one();
        boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
        try_num += 1;
    }
}

}  // namespace logutil
