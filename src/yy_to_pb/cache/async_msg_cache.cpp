// Author: LarryMeng, User, User, User.

#include "async_msg_cache.h"

AsyncMsgCache::AsyncMsgCache()
    : kMaxMem(5 * 1024 * 1024 * 1024ULL)
    , kMaxFileSize(50 * 1024 * 1024ULL)
    , kReadBatchSize(10)
    , kWaitBeCallbackWhenDump(5000)
    , kStoreSize(500 * 1024) {}

AsyncMsgCache::~AsyncMsgCache() {}

bool AsyncMsgCache::Init(int mem_timeout, uint32_t max_mem_mb, const string &file_dir, const string &ident,
                         uint32_t max_file_size_mb, int read_batch_size, int qps, uint32_t wait_be_callback_when_dump,
                         uint64_t write_memory_threshold, uint64_t store_size) {
    const_cast<uint64_t &>(kMaxMem)      = (uint64_t)max_mem_mb * 1024 * 1024;
    const_cast<uint64_t &>(kMaxFileSize) = (uint64_t)max_file_size_mb * 1024 * 1024;

    sort_mem_cache_.Init(mem_timeout);
    if (!file_cache_.Init(file_dir, ident, kMaxFileSize, write_memory_threshold)) {
        LOG(ERROR) << "init file cache failed.";
        return false;
    }

    datum_qps_ = qps;
    LOG(INFO) << "set datum qps: " << qps;

    const_cast<int &>(kReadBatchSize) = (0 == read_batch_size ? kReadBatchSize : read_batch_size);
    const_cast<uint64_t &>(kWaitBeCallbackWhenDump) =
        (0 == wait_be_callback_when_dump ? kWaitBeCallbackWhenDump : wait_be_callback_when_dump);

    const_cast<size_t &>(kStoreSize) = (0 == store_size ? kStoreSize : store_size);
    return true;
}

bool AsyncMsgCache::Quit() {
    file_cache_.DumpReadFilePtr();
    FlushMemCache();
    return file_cache_.Quit();
}

bool AsyncMsgCache::SendOrCache(boost::shared_ptr<xxx::CacheItem> msg) {
    // 检查数据是否在文件中，或者内存是否超限
    if ((!file_cache_.DataInFiles() || (file_cache_.DataInFiles() && file_cache_.CanWriteMemory())) &&
        sort_mem_cache_.GetBytes() < kMaxMem && remain_qps_.fetch_sub(1) > 0) {
        // 添加数据到内存缓存队列: 先添加进内存，避免发送返回在内存找不到对应消息
        size_t cache_size = sort_mem_cache_.AddMessage(msg->msg_id(), msg, msg->ByteSizeLong());
        // 异步发送消息
        xxx::Singleton<BeClient>::get()->SendToBeAsync(msg);
        // 统计
        xxx::Singleton<PbBvarRequestRecorder>::get()->send_normal_count();
        return true;
    }

    // 存储数据到文件缓存队列
    std::string serialize;
    if (!msg->SerializeToString(&serialize)) {
        LOG(ERROR) << "msg serialize to string failed, msg:" << msg->msg_id() << ", ip:" << msg->rip();
        return false;
    }

    if (!file_cache_.Append(serialize.c_str(), serialize.size())) {
        LOG(ERROR) << "append to file cache failed, msg:" << msg->msg_id() << ", ip:" << msg->rip();
        return false;
    }
    return true;
}

bool AsyncMsgCache::SendTimeoutMsg() {
    // qps未超限时, 读取内存缓存超时数据重发.
    if (remain_qps_.fetch_sub(1) > 0) {
        std::vector<boost::shared_ptr<xxx::CacheItem>> vec;
        sort_mem_cache_.BatchGetNextTimeoutMsg(&vec, kStoreSize);

        // 无超时数据
        if (vec.empty()) {
            // 将减少的量1加回
            remain_qps_.fetch_add(1);
            return false;
        }

        // 批量重传
        xxx::Singleton<BeClient>::get()->BatchSendToBeAsync(vec);
        // 如果往后端的使用的是真正的批量重传的话（即一次请求传递多个数据）, 是不需要减qps的.
        remain_qps_.fetch_sub(vec.size() - 1);
        // 统计个数
        xxx::Singleton<PbBvarRequestRecorder>::get()->send_timeout_count(vec.size());
        return true;
    }
    return false;
}

bool AsyncMsgCache::SendBackupMsg() {
    // 数据在文件缓存，内存缓存未超限，qps未超限时，读取文件缓存数据来发送
    if (file_cache_.DataInFiles() && sort_mem_cache_.GetBytes() < kMaxMem && remain_qps_.fetch_sub(1) > 0) {
        vector<boost::shared_ptr<xxx::CacheItem>> item_vec;
        item_vec.reserve(kReadBatchSize);

        vector<string> record_vec;
        record_vec.reserve(kReadBatchSize);
        size_t curr_total_size = 0;
        int send_count         = 0;  // 往be发送的次数

        // 批量读取
        file_cache_.BatchRead(&record_vec, kReadBatchSize);
        for (const auto &str_msg : record_vec) {
            try {
                // 反序列化
                auto msg = boost::make_shared<xxx::CacheItem>();
                if (!msg->ParseFromString(str_msg)) {
                    LOG(ERROR) << "parse data from string to pb fail";
                    continue;
                }
                // 先添加进内存再发送, 避免发送返回在内存找不到对应消息.
                sort_mem_cache_.AddMessage(msg->msg_id(), msg, msg->ByteSizeLong());
                item_vec.push_back(msg);
                curr_total_size += msg->ByteSizeLong();
                if (curr_total_size >= kStoreSize) {
                    // 批量重传
                    xxx::Singleton<BeClient>::get()->BatchSendToBeAsync(item_vec);
                    item_vec.clear();
                    curr_total_size = 0;
                    send_count += 1;
                    // 统计个数
                    xxx::Singleton<PbBvarRequestRecorder>::get()->send_backup_count(item_vec.size());
                }
            } catch (const std::exception &e) {
                LOG(ERROR) << "send backup msg failed, msg:" << e.what();
            }
        }
        if (!(item_vec.empty())) {
            // 批量重传
            xxx::Singleton<BeClient>::get()->BatchSendToBeAsync(item_vec);
            send_count += 1;
            // 统计个数
            xxx::Singleton<PbBvarRequestRecorder>::get()->send_backup_count(item_vec.size());
        }

        // 说明有发送
        if (send_count > 0) {
            // 补上
            // 如果往后端的使用的是真正的批量重传的话（即一次请求传递多个数据）, 是不需要减qps的.
            remain_qps_.fetch_sub(send_count - 1);
            return true;
        } else {  // 无发送记录
            // 将减少的量1加回
            remain_qps_.fetch_add(1);
            return false;
        }
    }
    return false;
}

// bool AsyncMsgCache::SendBackupMsg() {
//     // 数据不在文件缓存，内存缓存未超限，qps未超限时，读取文件缓存数据来发送
//     if (file_cache_.DataInFiles() && sort_mem_cache_.GetBytes() < kMaxMem && remain_qps_.fetch_sub(1) > 0) {
//         bool result = true;
//         try {
//             // 保存batch发送的数据
//             auto cache_item_batch = boost::make_shared<xxx::CacheItemBatch>();
//             vector<string> record_vec;
//             record_vec.reserve(kReadBatchSize);
//             // 批量读取
//             file_cache_.BatchRead(&record_vec, kReadBatchSize);
//             for (const auto &str_msg : record_vec) {
//                 auto msg = boost::make_shared<xxx::CacheItem>();
//                 if (!msg->ParseFromString(str_msg)) {
//                     // 将减少的量1加回
//                     remain_qps_.fetch_add(1);
//                     LOG(ERROR) << "parse data from string to pb fail";
//                     // return false;
//                     continue;
//                 }
//
//                 // 判断文件缓存保存数组的size配额已满
//                 if (cache_item_batch->ByteSizeLong() + msg->ByteSizeLong() > kStoreSize) {
//                     // 当size配额已满时将当前数组发送，同时创建新的数组保存当前msg
//                     xxx::Singleton<BeClient>::get()->SendToBeAsync(cache_item_batch);
//                     cache_item_batch = boost::make_shared<xxx::CacheItemBatch>();
//                 }
//
//                 auto ptr = cache_item_batch->add_items();
//                 ptr      = msg.get();
//                 sort_mem_cache_.AddMessage(msg->msg_id(), msg, msg->ByteSizeLong());
//                 xxx::Singleton<PbBvarRequestRecorder>::get()->send_backup_count();
//             }
//             xxx::Singleton<BeClient>::get()->SendToBeAsync(cache_item_batch);
//         } catch (const std::exception &e) {
//             // 将减少的量1加回
//             remain_qps_.fetch_add(1);
//             LOG(ERROR) << "send backup msg failed, msg:" << e.what();
//             result = false;
//         }
//         return result;
//     }
//     return false;
// }
// void AsyncMsgCache::OutputReqInfo() {
//     size_t buffer_cnt  = curr_buffer_req_count_.get_value();
//     uint64_t total_cnt = curr_total_req_count_.get_value();
//     double ratio       = 0;
//     if (0 != total_cnt) {
//         ratio = (buffer_cnt * 10000 + 0.0) / total_cnt;
//     }
//     char sz_buf[64];
//     snprintf(sz_buf, sizeof(sz_buf), "%.4f%%%%", ratio);
//     LOG(INFO) << "curr_buffer_req=" << curr_buffer_req_count_.get_value()
//               << " curr_total_req=" << curr_total_req_count_.get_value() << " ratio=" << sz_buf;
// }
////////////////////////////////////////////////////////////////////////////////////////////////////
void AsyncMsgCache::FlushMemCache() {
    // 准备记录last_tm
    sort_mem_cache_.PrepareCallback();
    LOG(INFO) << "PrepareCallback";
    while (true) {
        bthread_usleep(kCheckCallbackInterval);
        if (sort_mem_cache_.DurationFromLastCallback() >= kWaitBeCallbackWhenDump) {
            break;
        }
    }
    // 停止调用callback
    sort_mem_cache_.EndCallback();
    bthread_usleep(100 * 1000);
    LOG(INFO) << "EndCallback";

    // 进程退出时，将内存缓存数据刷到文件缓存中
    vector<boost::shared_ptr<xxx::CacheItem>> vec;
    sort_mem_cache_.BatchReleaseNextMsg(&vec);
    uint64_t counter = 0;
    for (const auto &msg : vec) {
        if (!msg) continue;
        std::string serialize;
        if (!msg->SerializeToString(&serialize)) {
            LOG(ERROR) << "msg serialize to string failed, msg:" << msg->msg_id() << ", ip:" << msg->rip();
            continue;
        }

        if (!file_cache_.Append(serialize.c_str(), serialize.size())) {
            LOG(ERROR) << "append to file cache failed, msg:" << msg->msg_id();
        }
        counter += 1;
    }
    LOG(INFO) << "counter_of_dump_memory_items_into_cache_files: " << counter;
}
