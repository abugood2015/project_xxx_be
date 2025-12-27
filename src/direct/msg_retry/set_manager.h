// Author: Larry Meng
#pragma once

#include <stdlib.h>

#include <butil/logging.h>
#include <butil/scoped_lock.h>
#include <butil/synchronization/lock.h>

#include <atomic>
#include <algorithm>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "logutil/curr_min_ptr.h"
#include "logutil/util.h"

#include "logutil.pb.h"
#include "logutil/wal_manager.h"

using std::vector;

namespace msg_retry {

/**
 * 集合数据项
 */
struct SetItem {
    std::shared_ptr<xxx::logutil::WalItem> item;  // 数据项的智能指针

    // 方便构造
    explicit SetItem(std::shared_ptr<xxx::logutil::WalItem> _item) : item(_item) {}

    // 重载<运算符, 用于去重和排序.
    bool operator<(const struct SetItem &right) const {
        // 根据ptr去重
        if (this->item->ptr() == right.item->ptr()) {
            return false;
        }
        // 按照ptr升序
        return this->item->ptr() < right.item->ptr();
    }
};

/**
 * 待处理集合管理器
 */
class SetManager {
 public:
    explicit SetManager(int cluster_id);
    ~SetManager();

    /**
     * @brief 初始化
     *
     * @param `dir`       文件目录, 用于存盘文件.
     * @param `p_ptr_vec` 存储存盘的ptr
     * @param `b_slaved`  是否副集群
     */
    void Init(const std::string &dir, std::vector<uint64_t> *p_ptr_vec, bool b_slaved);

    /**
     * @brief 初始化
     *
     * @param `ptr_vec`       ptr数组
     * @param `p_wal_manager` WAL失败文件管理器指针
     */
    void InitData(const std::vector<uint64_t> &ptr_vec, logutil::WalManager *p_wal_manager);

    /**
     * @brief 将数据项添加到待处理集合
     *
     * @param `item` 数据项的智能指针
     */
    void AddPending(std::shared_ptr<xxx::logutil::WalItem> item);

    /**
     * @brief 从待处理集合中删除数据项
     *
     * @param `item` 数据项的智能指针
     */
    void Delete(std::shared_ptr<xxx::logutil::WalItem> item);

    /**
     * @brief 标记待处理集合中数据项的状态为失败
     *
     * @param `item` 数据项的智能指针
     */
    void MarkFailed(std::shared_ptr<xxx::logutil::WalItem> item) {
        std::lock_guard<butil::Mutex> lock(pending_mutex_);
        // false: 待处理状态.
        // true : 失败状态.
        item->set_status(true);
    }
    static void MarkFailedWithoutLock(std::shared_ptr<xxx::logutil::WalItem> item) { item->set_status(true); }

    /**
     * @brief 标记待处理集合中数据项的状态为待处理
     *
     * @param `item` 数据项的智能指针
     */
    static void MarkPending(std::shared_ptr<xxx::logutil::WalItem> item) {
        // false: 待处理状态.
        // true : 失败状态.
        item->set_status(false);
    }

    /**
     * @brief 从待处理集合获取失败状态的数据项
     *
     * @param `p_vec` 存储
     *
     * @return 失败数据项
     */
    void GetFailed(vector<std::shared_ptr<xxx::logutil::WalItem>> *p_vec);

    /**
     * @brief 集合大小
     *
     * @return size
     */
    uint32_t Size() { return pending_set_size_; }

    /**
     * @brief 获取集合当前最小的偏移，以便删除WAL文件。
     *
     * @return min_offset
     */
    uint64_t GetMinOffset();

    /**
     * @brief 更新最近一次的读offset
     * 由重传发送线程在每次添加到待处理集合后更新。
     *
     * @param offset 读offset
     */
    void UpdateLastReadOffset(uint64_t offset) { buffer_last_read_offset_ = offset; }

    /**
     * @brief 获取Buffer里最近一次的读offset
     * 用于初始化WALManager。
     *
     * @returns offset
     */
    uint64_t GetBufferLastReadOffset() const { return buffer_last_read_offset_; }

    /**
     * @brief 保存整个offset集合到磁盘(checkpoint线程定时调用)
     *
     * @returns 成功与否
     */
    bool DumpSet();

 private:
    /**
     * @brief 从磁盘加载offset集合(初始化时调用)
     *
     * @param `p_ptr_vec` 存储存盘的ptr
     */
    void LoadSet(std::vector<uint64_t> *p_ptr_vec);

 private:
    const int kClusterId;
    bool b_slaved_;  // 是否副集群

    // 集合的锁
    butil::Mutex pending_mutex_;
    // 待处理集合：使用set，底层用红黑树实现，可以方便取最小值。
    std::set<SetItem> pending_set_;
    // 集合的大小
    std::atomic<uint32_t> pending_set_size_;

    // 写入待处理集合最近一次的offset(用于读失败WAL文件的初始化)
    std::atomic<uint64_t> buffer_last_read_offset_;
    // WAL失败文件管理器指针
    logutil::WalManager *p_wal_manager_;

    // 目录
    const std::string kDir;
    // 文件名
    static const char *kPendingSetFileName;
    static const char *kLastOffsetFileName;
};

}  // namespace msg_retry
