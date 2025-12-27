// Author: LarryMeng, User, User, User.
#pragma once

#include <butil/atomicops.h>
#include <butil/logging.h>
#include <butil/scoped_lock.h>
#include <butil/synchronization/lock.h>
#include <bvar/bvar.h>
#include <xxx/singleton.h>
#include <gflags/gflags.h>

#include <string>
#include <vector>

#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>

#include "read_write_detach_file_caches.h"
#include "sort_mem_cache.h"
#include "stat/bvar_request_recorder.h"
#include "client/be_client.h"

#include "xxx_pb.pb.h"

using std::string;
using std::vector;

/**
 * 异步消息缓存
 * 包含内存缓存和文件缓存，当消息量大于内存最大限制时，消息将缓存到文件中.
 * 统一了消息发送的入口，提供qps限制机制，并提供了qps设置接口.
 */
class AsyncMsgCache {
 public:
    // 构造与析构
    AsyncMsgCache();
    ~AsyncMsgCache();

    /**
     * @brief 初始化
     *
     * @param `mem_timeout` 数据项在内存缓存的超时时间(单位秒)
     * @param `max_mem_mb`  内存缓存的容量, 单位MB.
     * @param `file_dir`         文件缓存的数据目录
     * @param `ident`            文件缓存的文件名前缀
     * @param `max_file_size_mb` 单个缓存文件的容量, 单位MB.
     * @param `read_batch_size`  一次读取记录的条数(批量读取)
     * @param `qps` 基准qps
     * @param `wait_be_callback_when_dump` 退出时等待最后一个callbakc的时间, 单位毫秒.
     * @param `write_memory_threshold`     读写同一文件相差小于该阈值时写操作直接保存在内存缓冲区, 单位字节.
     * @param `store_size` 超时重传和文件缓存发送数据长度阈值.
     *
     * @returns 成功与否
     */
    bool Init(int mem_timeout, uint32_t max_mem_mb, const string &file_dir, const string &ident,
              uint32_t max_file_size_mb, int read_batch_size, int qps, uint32_t wait_be_callback_when_dump,
              uint64_t write_memory_threshold, uint64_t store_size);

    /**
     * @brief 退出
     *
     * @returns 成功与否
     */
    bool Quit();

    /**
     * @brief 直接发送Be或者缓存
     * 由主线程实时接收SDK上报时调用
     *
     * @param `msg` 消息的指针
     *
     * @returns 成功与否
     */
    bool SendOrCache(boost::shared_ptr<xxx::CacheItem> msg);

    /**
     * @brief 重发内存缓存超时的消息
     * 由超时重传线程调用.
     *
     * @returns true: 存在超时消息且qps未超限
     *         false: 不存在超时消息或者qps不足
     */
    bool SendTimeoutMsg();

    /**
     * @brief 发送文件缓存的消息
     * 由文件缓存发送线程调用.
     *
     * @returns true: 文件缓存存在消息
     *         false: 文件缓存不存在消息 或 内存缓存超限 或 qps不足
     */
    bool SendBackupMsg();

    /**
     * @brief 从内存缓存中删除单条消息
     * 由Be客户端的回调函数调用.
     *
     * @param `msg_id` 消息id
     */
    void RemoveSingleMsg(uint64_t msg_id) { sort_mem_cache_.RemoveSingleMessage(msg_id); }

    /**
     * @brief 从内存缓存中批量删除消息
     * 由Be客户端的回调函数调用.
     *
     * @param `arr` 消息id数组
     */
    void BatchRemoveMsg(const google::protobuf::RepeatedField<uint64_t> &arr) {
        sort_mem_cache_.BatchRemoveMessage(arr);
    }

    void ResetDatumQps(int qps) { datum_qps_ = qps; }
    void ReLoadQps() { remain_qps_.store(datum_qps_); }

    // 获取文件缓存大小
    uint64_t GetCacheFilesSize() { return file_cache_.GetSize(); }
    // 获取内存大小用于日志输出，方便查看问题
    uint64_t GetBytes() { return sort_mem_cache_.GetBytes(); }

    // 获取基准qps
    int GetDatumQps() { return datum_qps_; }
    // 获取qps剩余计数值
    int GetRemainQps() { return remain_qps_.load(); }

    /**
     * @brief 读指针信息存盘
     * 由单独线程定期调用
     */
    void DumpReadPtr() { file_cache_.DumpReadFilePtr(); }

 private:
    /**
     * @brief 将内存缓存数据刷新到文件
     * 退出时调用
     */
    void FlushMemCache();

 private:
    SortMemCache sort_mem_cache_;           // 内存缓存
    ReadWriteDetachFileCaches file_cache_;  // 文件缓存

    const uint64_t kMaxMem;  // 内存缓存的容量(单位字节), 超过时数据将保存到文件缓存.
    const uint64_t kMaxFileSize;  // 单个缓存文件的容量(单位字节), 超过时数据将保存到下一个文件缓存.

    int datum_qps_;                  // 基准qps, 用于动态调整向后端发送的速度.
    butil::atomic<int> remain_qps_;  // qps剩余计数, 每秒钟由reissue线程进行重置.

    // 一次读取记录的条数(批量读取)
    const int kReadBatchSize;
    // 退出时等待最后一个callbakc的时间, 单位毫秒.
    const uint64_t kWaitBeCallbackWhenDump;
    // 检查callback的间隔, 单位微秒.
    static const uint64_t kCheckCallbackInterval = 500 * 1000;

    // 数组保存数据size的阈值
    size_t kStoreSize;
};

