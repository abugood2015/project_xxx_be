// Author: Larry Meng
//
// 同步文件
// 问题：当读的速度赶上写时，会出现写的内容读不到的情况。
// 解决：开启一个单独的线程，调用sync_file_range()将已读偏移之后的数据同步到磁盘。

#ifndef xxx_LOGUTIL_SYNC_FILE_H_
#define xxx_LOGUTIL_SYNC_FILE_H_

#include <chrono>  // NOLINT
#include <thread>  // NOLINT

#include <boost/noncopyable.hpp>
#include <boost/atomic.hpp>
#include <boost/thread/mutex.hpp>
#include <boost/thread/condition_variable.hpp>

#include "logutil/util.h"

namespace logutil {

class SyncFile : boost::noncopyable {
 public:
    SyncFile();
    ~SyncFile();

    /**
     * @brief 初始化
     *
     * @param [cb]: 日志回调函数
     */
    void Init(const LogCallback& cb);

    /**
     * @brief 更新目标文件fd
     * 当写满一个文件而重新打开下一个文件时, 写线程调用.
     * WAL初始化时也要调用!
     *
     * @param [fd]: 当前要写入的文件fd
     */
    void update_fd(int fd);

    /**
     * @brief 更新读写偏移
     * 读写差距小于指定阈值时, 读线程调用.
     *
     * @param [read_offset]: 当前的已读偏移
     * @param [write_offset]: 当前的最近一次的写偏移
     */
    void update_offset(uint32_t read_offset, uint32_t write_offset);

    // /**
    //  * @brief 更新读偏移
    //  * 读写差距小于指定阈值时, 读线程调用.
    //  *
    //  * @param [offset]: 当前的已读偏移
    //  */
    // void update_read_offset(uint32_t offset);

    // /**
    //  * @brief 更新写偏移
    //  * 距小于指定阈值时, 读线程调用.
    //  *
    //  * @param [offset]: 当前的已读偏移
    //  */
    // void update_read_offset(uint32_t offset);

    /**
     * @brief 本线程的入口函数
     * 等待读线程的通知, 然后进行同步磁盘操作.
     */
    void run();

    /**
     * @brief 退出
     */
    void stop();

 private:
    // 用于WAL读写线程的数据更新与本线程的读取.
    struct SyncFileOffset {
        int fd;                 // 当前写文件的fd(同步数据的目标文件)
        uint32_t read_offset;   // 当前的读偏移
        uint32_t write_offset;  // 当前的写偏移

        // 构造函数
        SyncFileOffset() : fd(0), read_offset(0), write_offset(0) {}
        SyncFileOffset(int _fd, uint32_t rd, int32_t wr) : fd(_fd), read_offset(rd), write_offset(wr) {}
    };
    boost::atomic<SyncFileOffset> sync_;

    // 上次刷磁盘时的写偏移
    // 避免因读线程频繁通知造成多次重复刷磁盘!
    uint32_t last_write_offset_;

    // 用于：当读写差距到达指定阈值时, 读线程通过条件变量通知本线程.
    boost::mutex mutex_;
    boost::condition_variable cv_;

    // 日志回调函数
    LogCallback log_cb_;
    static const int kMaxLogSize = 300;

    // 是否退出
    bool stop_;
    // 是否处在循环之中
    bool loop_;

 public:
    // 同步磁盘IO操作前的休眠, 单位毫秒.
    static int kSleepMsBeforeSync;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_SYNC_FILE_H_

