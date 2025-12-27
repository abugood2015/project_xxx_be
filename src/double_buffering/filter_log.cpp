// Author: Larry Meng

#include "filter_log.h"

#include <chrono>  // NOLINT
#include <thread>  // NOLINT

const char *FilterLog::kAllRegion = "*";

FilterLog::FilterLog() : enable_(false) { rand_seed_ = (unsigned int)time(0); }

FilterLog::~FilterLog() {}
////////////////////////////////////////////////////////////////////////////////////////////////////
void FilterLog::Init(const vector<FilterInfo> &vec) {
    std::shared_ptr<FilterLogItem> read_ptr  = ReadBufferPtr();
    std::shared_ptr<FilterLogItem> write_ptr = WriteBufferPtr();

    read_ptr->reserve(1000);
    write_ptr->reserve(1000);

    read_ptr->clear();
    write_ptr->clear();
    last_loaded_vec_.clear();

    // 往读写缓冲都写入相同的数据
    LoadData(vec, read_ptr);
    LoadData(vec, write_ptr);
}

void FilterLog::Write(const vector<FilterInfo> &vec) {
    while (true) {
        // 对缓冲进行写操作
        int iret = WriteBufer(&vec);
        if (0 != iret) {  // 等待
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            continue;
        }
        break;
    }
}

bool FilterLog::JudgeFilter(uint32_t app_id, const string &topic, const string &region) {
    // true表示要过滤
    bool b_filter = true;
    if (!enable_) {  // 功能尚未开启
        return !b_filter;
    }

    // 读缓冲智能指针, 作用域须在整个函数内以便"阻碍"当前读缓冲区被交换.
    std::shared_ptr<FilterLogItem> ptr = ReadBufferPtr();

    auto app_id_search = ptr->find(app_id);
    if (ptr->end() != app_id_search) {  // app_id存在
        auto topic_search = app_id_search->second.find(topic);
        if (app_id_search->second.end() != topic_search) {  // topic存在
            // 指定国家的记录是否存在
            auto region_search = topic_search->second.find(region);
            // 不存在再看看是否存在不指定国家
            if (topic_search->second.end() == region_search) {
                region_search = topic_search->second.find(kAllRegion);
            }
            if (topic_search->second.end() != region_search) {  // region存储
                // 丢弃的概率
                int ratio = region_search->second;
                // 范围[1, 101)的整型, 即 1 <= x <= 100.
                int rand_num = rand_r(&rand_seed_) % 100 + 1;
                if (rand_num <= ratio) {
                    return b_filter;
                }
            }
        }
    }

    return !b_filter;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
bool FilterLog::WriteBufferImpl(std::shared_ptr<FilterLogItem> write_ptr, std::shared_ptr<FilterLogItem> read_ptr,
                                const void *args) {
    // 目标写缓冲区要保持与当前读缓冲区的一致
    if (!(last_loaded_vec_.empty())) {
        LoadData(last_loaded_vec_, write_ptr);
    }

    // 新数据加载到目标写缓冲区
    vector<FilterInfo> *p_vec = (vector<FilterInfo> *)args;
    LoadData(*p_vec, write_ptr);

    // 保存
    last_loaded_vec_ = *p_vec;

    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void FilterLog::LoadData(const vector<FilterInfo> &vec, std::shared_ptr<FilterLogItem> ptr) {
    for (const auto &iter : vec) {
        // 国家为空串时, 用"*"替换.
        string final_region = iter.region;
        if (final_region.empty() || " " == final_region) {
            final_region = kAllRegion;
        }

        if (STATUS_NOR == iter.status) {  // 添加
            (*ptr)[iter.app_id][iter.topic][final_region] = iter.ratio;
        } else {  // 删除
            auto app_id_search = ptr->find(iter.app_id);
            if (ptr->end() != app_id_search) {  // app_id存在
                auto topic_search = app_id_search->second.find(iter.topic);
                if (app_id_search->second.end() != topic_search) {  // topic存在
                    // 从map[app_id][topic]中删除key=region的记录
                    topic_search->second.erase(final_region);
                }
            }
        }
    }
}
