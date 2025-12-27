// Author: LarryMeng, User, User, User.
#pragma once

#include <stdlib.h>
#include <stdio.h>

#include <butil/logging.h>
#include <google/protobuf/repeated_field.h>

#include <list>
#include <map>
#include <vector>
#include <utility>

#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>
#include <boost/thread/mutex.hpp>

#include "xxx_pb.pb.h"

/**
 * 内存缓存模版类, 同时具备map映射搜索和list链式搜索功能.
 *
 * 链表保存的是消息id, 并按访问时间(即最近一次发送给BE时间戳)从小(老)到大(新)有序存储, 目的是按序获取最先超时数据项.
 * 字典key是消息id, value是pair<数据项DataItem指针, 消息id在链表的迭代器>, 目的有2个:
 * 1) 快速定位消息实体.
 * 2) 在链表中删除.
 */
class SortMemCache {
 public:
    typedef uint64_t KeyType;                             // 消息id(也就是字典key)类型
    typedef xxx::CacheItem DataType;                    // 消息实体类型
    typedef std::list<KeyType> SortListType;              // 链表类型
    typedef SortListType::iterator SortListTypeIterator;  // 链表迭代器类型

    /**
     * 数据项
     */
    struct DataItem {
        boost::shared_ptr<DataType> msg;  // 消息实体的智能指针
        int query_times;                  // 访问次数(即发送给BE)
        time_t last_send_time;            // 最近一次访问时间戳
        size_t sz;                        // 消息的大小
    };
    typedef DataItem ValueType;

    // 字典类型: 将链表迭代器指针做为数据项一部分存入map, 建立map和list的关联关系.
    typedef std::map<KeyType, std::pair<boost::shared_ptr<ValueType>, SortListType::iterator>> MemSortMap;
    typedef typename MemSortMap::iterator MemSortMapIterator;

    /**
     * @brief 构造函数
     */
    SortMemCache()
        : kTimeout(60), curr_size_(0), prepare_callback_(false), callback_last_tm_(0), end_callback_(false) {}
    ~SortMemCache() {}

    /**
     * @brief 初始化
     *
     * @param `timeout` 数据项在内存缓存的超时时间(单位秒)
     */
    bool Init(int timeout) {
        const_cast<int &>(kTimeout) = timeout;
        return true;
    }

    /**
     * @brief 添加消息到内存缓存
     *
     * @param `k`   消息id
     * @param `msg` 消息的指针
     * @param `sz`  消息的大小
     *
     * @returns 当前内存缓存消息的个数
     */
    size_t AddMessage(KeyType k, boost::shared_ptr<DataType> msg, size_t sz);

    /**
     * @brief 批量获取超时消息
     *
     * @param `p_vec`    保存得到的超时信息
     * @param `kMaxSize` 批量消息的size阈值
     */
    void BatchGetNextTimeoutMsg(std::vector<boost::shared_ptr<DataType>> *p_vec, const size_t kMaxSize);

    /**
     * @brief 批量获取各数据项
     *
     * @param `p_vec`  保存得到的信息
     */
    void BatchReleaseNextMsg(std::vector<boost::shared_ptr<DataType>> *p_vec);

    /**
     * @brief 从内存缓存中移除单个消息
     *
     * @param `k` 消息id
     */
    void RemoveSingleMessage(KeyType k);

    /**
     * @brief 批量从内存缓存中移除消息
     *
     * @param `arr` 消息id数组
     */
    void BatchRemoveMessage(const google::protobuf::RepeatedField<KeyType> &arr);

    /**
     * @brief 获取当前内存缓存大小
     *
     * @returns 当前内存缓存大小, 单位字节.
     */
    uint64_t GetBytes() { return curr_size_; }

    // 准备记录last_tm
    void PrepareCallback() {
        callback_last_tm_ = butil::gettimeofday_ms();
        prepare_callback_ = true;
    }

    // 上次callback到现在的时间间隔, 单位毫秒.
    uint64_t DurationFromLastCallback() { return butil::gettimeofday_ms() - callback_last_tm_; }
    // 停止调用callback
    void EndCallback() { end_callback_ = true; }

 private:
    /**
     * @brief 获取下一个超时消息
     *
     * @returns 消息 or 空
     */
    boost::shared_ptr<DataType> GetNextTimeoutMsgImpl();

    /**
     * @brief 按序获取各数据项
     *
     * @returns 消息 or 空
     */
    boost::shared_ptr<DataType> ReleaseNextMsgImpl();

    /**
     * @brief 从内存缓存中移除消息
     *
     * @param `k` 消息id
     */
    void RemoveMessageImpl(KeyType k);

 private:
    const int kTimeout;  // 数据项在内存缓存的超时时间(单位秒)

    SortListType sort_list_;  // 链表, 保存消息的id.
    MemSortMap mem_sort_map_;  // 消息字典, key是消息id, value是一个pair<消息指针, 消息id在链表的迭代器>.
    boost::mutex mutex_;               // 互斥
    std::atomic<uint64_t> curr_size_;  // 当前缓存的大小, 单位字节.

    std::atomic<bool> prepare_callback_;      // 是否准备记录last_tm了
    std::atomic<uint64_t> callback_last_tm_;  // 上一次callbakc的时间戳, 单位毫秒.
    std::atomic<bool> end_callback_;          // 是否停止调用callback
};

