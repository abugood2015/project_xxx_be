// Author: LarryMeng, User, User, User.

#include "sort_mem_cache.h"

size_t SortMemCache::AddMessage(KeyType k, boost::shared_ptr<DataType> msg, size_t sz) {
    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    auto iter = mem_sort_map_.find(k);
    if (iter != mem_sort_map_.end()) {
        // 当前缓存请求的个数
        size_t list_size = sort_list_.size();
        LOG(WARNING) << "add message find duplicate key, k=" << k;
        return list_size;
    }

    boost::shared_ptr<ValueType> value = boost::make_shared<ValueType>();
    value->msg                         = msg;
    value->query_times                 = 1;
    value->last_send_time              = time(NULL);
    value->sz                          = sz;

    // 最新消息插入链表最后
    SortListTypeIterator it = sort_list_.insert(sort_list_.end(), k);
    // 插入对应数据项到map
    mem_sort_map_.insert(std::make_pair(k, std::make_pair(value, it)));
    // 当前缓存请求的个数
    size_t list_size = sort_list_.size();

    curr_size_ += sz;
    return list_size;
}

void SortMemCache::BatchGetNextTimeoutMsg(std::vector<boost::shared_ptr<DataType>> *p_vec, const size_t kMaxSize) {
    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    size_t curr_total_size = 0;
    while (true) {
        boost::shared_ptr<DataType> msg = GetNextTimeoutMsgImpl();
        if (!msg) {
            break;
        }
        p_vec->push_back(msg);
        curr_total_size += msg->ByteSizeLong();
        if (curr_total_size >= kMaxSize) {
            break;
        }
    }
}

void SortMemCache::BatchReleaseNextMsg(std::vector<boost::shared_ptr<DataType>> *p_vec) {
    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    while (true) {
        boost::shared_ptr<DataType> msg = ReleaseNextMsgImpl();
        if (!msg) {
            break;
        }
        p_vec->push_back(msg);
    }
}

void SortMemCache::RemoveSingleMessage(KeyType k) {
    // 开始记录上次callback时间戳
    if (prepare_callback_) {
        callback_last_tm_ = butil::gettimeofday_ms();
    }
    // 停止callbakc
    if (end_callback_) {
        LOG(INFO) << "end_callback k=" << k;
        return;
    }

    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    // 具体实现
    RemoveMessageImpl(k);
}

void SortMemCache::BatchRemoveMessage(const google::protobuf::RepeatedField<KeyType> &arr) {
    // 开始记录上次callback时间戳
    if (prepare_callback_) {
        callback_last_tm_ = butil::gettimeofday_ms();
    }
    // 停止callbakc
    if (end_callback_) {
        LOG(INFO) << "end_callback size=" << arr.size();
        return;
    }

    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);

    // 批量删除
    for (int idx = 0; idx < arr.size(); ++idx) {
        RemoveMessageImpl(arr.Get(idx));
    }
}
////////////////////////////////////////////////////////////////////////////////
boost::shared_ptr<SortMemCache::DataType> SortMemCache::GetNextTimeoutMsgImpl() {
    // 链表为空
    if (sort_list_.empty()) {
        return boost::shared_ptr<DataType>();
    }

    // 获取list队列头的key
    KeyType k = sort_list_.front();
    // 根据key获取map对应数据项
    MemSortMapIterator mem_msg = mem_sort_map_.find(k);
    if (mem_msg == mem_sort_map_.end()) {  // 字典不存在msg_id
        sort_list_.pop_front();
        LOG(ERROR) << "SortMemCache::GetNextTimeoutMsg, can't find value from memory sort map, key=" << k;
        return boost::shared_ptr<DataType>();
    }
    boost::shared_ptr<ValueType> v = mem_msg->second.first;
    time_t curr                    = time(NULL);
    if (curr - v->last_send_time < kTimeout) {  // 未超时
        return boost::shared_ptr<DataType>();
    }

    // 重置访问时间
    v->last_send_time = curr;
    // 设置消息重发的次数.
    v->msg->set_retry_num(v->query_times);
    v->query_times += 1;

    // 将最新访问的元素更新到队列最后, 并更新对应的迭代器.
    sort_list_.pop_front();
    SortListTypeIterator it = sort_list_.insert(sort_list_.end(), k);
    mem_msg->second.second  = it;

    return v->msg;
}

boost::shared_ptr<SortMemCache::DataType> SortMemCache::ReleaseNextMsgImpl() {
    // 链表为空
    if (sort_list_.empty()) {
        return boost::shared_ptr<DataType>();
    }

    // 从链表头部弹出一个msg_id
    KeyType k = sort_list_.front();
    sort_list_.pop_front();
    MemSortMapIterator mem_msg = mem_sort_map_.find(k);
    if (mem_msg == mem_sort_map_.end()) {  // 字典不存在msg_id
        LOG(ERROR) << "SortMemCache::ReleaseNextMsg, can't find value from memory sort map, key=" << k;
        return boost::shared_ptr<DataType>();
    }
    boost::shared_ptr<ValueType> v = mem_msg->second.first;
    boost::shared_ptr<DataType> dt = v->msg;

    // 从map移除
    mem_sort_map_.erase(mem_msg);

    return dt;
}

void SortMemCache::RemoveMessageImpl(SortMemCache::KeyType k) {
    // 先通过key到map里获取数据项及list的指针
    MemSortMapIterator mem_msg = mem_sort_map_.find(k);
    if (mem_msg == mem_sort_map_.end()) {
        LOG(ERROR) << "SortMemCache::removeMessage, can't find value from memory sort map, key:" << k;
        return;
    }

    // 从list移除
    sort_list_.erase(mem_msg->second.second);
    boost::shared_ptr<ValueType> dt = mem_msg->second.first;
    curr_size_ -= dt->sz;

    // 从map移除
    mem_sort_map_.erase(mem_msg);
}

