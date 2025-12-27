// Author: Larry Meng
//
// 初始化:
// 1) 读取指定目录下的wal文件(很可能多个),
// 最小的文件号记为min_fileno, 最大的文件号记为written_fileno.
// 分解curr-min-ptr -> {read_fileno, read_offset}
// 2) {written_fileno, written_offset} -> start_written_ptr
//
// check-point线程:
// 将curr-min-ptr分解出fileno记为check_fileno.
// 如果check_fileno大于read_fileno则输出警告(不应该出现这种情况)并返回.
// 删除checkpoint之前的文件并更新min_fileno.
//
// 写入操作:
// 将消息写入当前文件
//
// 批量写入后的回调:
// 更新written_offset(原子操作).
//
// 文件写满的回调:
// ++written_fileno并重置written_offset为0(这两个步骤是原子操作).
//
// 读操作:
// while循环:
//   原子地读取written_fileno和written_offset.
//   if read_fileno < written_fileno:
//     iret = Read()
//     if "EOF" == iret:
//       ++read_fileno;
//       重设read_offset为0;
//       continue;
//     else:
//       更新read_offset;
//       return XXX;
//   else:
//     if read_offset >= written_offset:
//       return "EOF";
//     else:
//       iret = Read()
//       if "EOF" == iret:
//         输出警告(不应该出现这种情况)并返回"EOF".
//       更新read_offset;
//       return XXX;
//  注意: 要判断是否过滤succ!
//  判断: start_written_ptr之前要过滤succ的数据.

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <butil/logging.h>
#include <boost/noncopyable.hpp>
#include <boost/atomic.hpp>
#include <boost/thread/mutex.hpp>

#include "logutil/block_writer.h"
#include "logutil/block_reader.h"
#include "logutil/batch_writer.h"
#include "logutil/posix_file.h"
#include "logutil/singleton.h"
#include "logutil/slice.h"
#include "logutil/status.h"
#include "logutil/sync_file.h"
#include "logutil/util.h"

#include "logutil.pb.h"

namespace logutil {

class WalManager : boost::noncopyable {
 public:
    WalManager(bool is_write, int id);
    ~WalManager();

    /**
     * @brief 初始化
     *
     * @param `dir`          文件目录
     * @param `read_ptr`     读ptr
     * @param `cb`           日志回调函数
     * @param `p_sync_file`  同步对象的指针
     * @param `p_max_fileno` 存储当前最大的文件号
     */
    void Init(const std::string& dir, uint64_t read_ptr, const LogCallback& cb, SyncFile* p_sync_file,
              uint32_t* p_max_fileno);

    /**
     * @brief 添加数据(可多线程调用)
     *
     * @param [item]: 数据项
     *
     * @return 表明成功与否
     */
    Status AddItem(const xxx::logutil::WalItem& item);

    /**
     * @brief 最近一次写入的指针(文件号+偏移)
     *
     * @return fp
     */
    FilePtr LastWrittenFp();

    /**
     * @brief 读取下一条数据(单线程)
     *
     * @param [p_item]: 保存读取到的数据项
     *
     * @return true: 读取成功
     *        false: 已达文件末尾(暂时没有数据)
     */
    bool Next(xxx::logutil::WalItem* p_item);

    /**
     * @brief 从指定偏移出获取消息, 初始化待处理集合时使用。
     *
     * @param offset 消息偏移
     *
     * @param p_item 保存读到的数据项
     *
     * @return true成功, false失败
     */
    bool GetOffsetItem(uint64_t offset, xxx::logutil::WalItem* p_item);

    /**
     * @brief check-point线程操作函数
     * 删除curr-min-ptr之前的wal文件.
     *
     * @param [curr_min_ptr]: ptr集合里当前最小值
     *
     * @return 表明成功与否
     */
    void CheckPoint(uint64_t curr_min_ptr);

    /**
     * @brief 计算读跟写之前的差距
     *
     * @param [curr_min_ptr]: ptr集合里当前最小值
     *
     * @return 表明成功与否
     */
    uint64_t Lag(uint64_t curr_min_ptr) {
        FilePtr wfp = written_ptr_.load();
        FilePtr cfp = FromPtr(curr_min_ptr);
        if (wfp.fileno == cfp.fileno) {  // 同一文件
            return (wfp.offset - cfp.offset);
        }
        return (kMaxFileSize - cfp.offset) + (wfp.fileno - cfp.fileno - 1) * kMaxFileSize + wfp.offset;
    }
    /**
     * @brief 计算当前读跟写之前的差距
     *
     * @return lag
     */
    uint64_t WRLag() {
        FilePtr wfp = written_ptr_.load();
        FilePtr cfp = normal_read_ptr_.load();
        if (wfp.fileno == cfp.fileno) {  // 同一文件
            return (wfp.offset - cfp.offset);
        }
        return (kMaxFileSize - cfp.offset) + (wfp.fileno - cfp.fileno - 1) * kMaxFileSize + wfp.offset;
    }

    void AddSyncWalManager(WalManager* p_wal_manager);

    void UpdateWritePtr(uint64_t wirte_ptr);

    void UpdateMinFileNo(uint32_t min_fileno);

 private:
    // 重置
    void Reset();

    /**
     * @brief 打开文件用于写入
     *
     * @param [b_trunc]: 截断(写满时)打开还是追加(程序启动时)打开.
     *
     * @return true: 打开成功
     *        false: 打开失败
     */
    bool OpenForWrite(bool b_trunc);

    /**
     * @brief 打开文件以便读取
     *
     * @return true: 打开成功
     *        false: 打开失败
     */
    bool OpenForRead(bool retry_read);

    /**
     * 写时回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 最后写入的偏移(end_offset)
     * `slice` : 每条消息的引用
     */
    // static void WriteCallback(uint32_t fileno, uint32_t offset, const Slice& slice) {
    //     // TODO(larry): 用brec的单例
    //     Singleton<WalManager>::instance().WriteCB(fileno, offset, slice);
    // }
    void WriteCB(uint32_t fileno, uint32_t offset, const Slice& slice);

    /**
     * 批量写入后的回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 最后写入的偏移(end_offset)
     */
    // static void BatchWriteCallback(uint32_t fileno, uint32_t offset) {
    //     // TODO(larry): 用brec的单例
    //     Singleton<WalManager>::instance().BatchWriteCB(fileno, offset);
    // }
    void BatchWriteCB(uint32_t fileno, uint32_t offset);

    /**
     * 文件写满时的回调
     *
     * `fileno`: 当前的文件号
     * `dest`: 用于设置新的指针
     * `writer`: 用于设置新的指针
     *
     * 返回值: 新的文件号
     */
    // static uint32_t FileFinishedCallback(uint32_t fileno, PosixFile** dest, Writer** writer) {
    //     // TODO(larry): 用brec的单例
    //     return Singleton<WalManager>::instance().FileFinishedCB(fileno, dest, writer);
    // }
    uint32_t FileFinishedCB(uint32_t fileno, PosixFile** dest, Writer** writer);

    // 读出一条消息
    bool ReadImpl(xxx::logutil::WalItem* p_item, std::string* scratch, uint32_t fileno, bool retry_read);
    // 成功读取的处理
    void ReadSucc(uint32_t fileno);

 private:
    int kId;                                          // 所属的集群, 用于写的WalManager kId为-1
    std::string wal_dir_;                             // 保存wal文件的目录
    bool b_write_;                                    // 标记是否是全局负责写的wal manager
    std::vector<WalManager*> read_wal_manager_array;  // 各集群读取wal的WalManager指针

    static const char* kFileNamePrefix;  // 文件名前缀
    static const uint64_t kMaxFileSize = 4UL * 1024 * 1024 * 1024;

    boost::atomic<FilePtr> normal_read_ptr_;  // 正常发送线程读取的文件偏移
    boost::atomic<FilePtr> retry_read_ptr_;   // 重传线程读取的文件偏移
    boost::atomic<FilePtr> written_ptr_;      // 当前写入的文件偏移
    boost::atomic<uint32_t> min_fileno_;      // 当前保留的最小文件号
    // uint64_t start_written_ptr_;          // 程序启动时开始写入的位置
    // uint64_t start_read_ptr_;  // 程序启动时开始读取的位置
    // uint64_t replay_ptr_;  // 重放的位置

    // 写文件
    PosixFile* dest_;
    BlockWriter* writer_;
    int curr_written_fd_;
    // 批量写
    BatchWriter* batch_writer_;
    // 读文件
    PosixFile* normal_source_;    // 正常发送线程
    PosixFile* retry_source_;     // 重传线程
    BlockReader* normal_reader_;  // 正常发送线程
    BlockReader* retry_reader_;   // 重传线程
    // 用于中途打开(多线程)
    boost::mutex halfway_mutex_;

    LogCallback log_cb_;
    static const int kMaxLogSize = 300;

    // 文件同步对象的指针
    SyncFile* sync_file_;

 public:
    // 同步磁盘IO操作前的休眠, 单位毫秒.
    static int kSleepMsBeforeSync;
};

}  // namespace logutil
