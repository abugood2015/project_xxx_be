// Author: user

#include "topic_appid_dbuf.h"

#include <utility>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT

TopicAppidDBuf::TopicAppidDBuf() : enable_(false) {}

TopicAppidDBuf::~TopicAppidDBuf() {}
////////////////////////////////////////////////////////////////////////////////////////////////////
void TopicAppidDBuf::Init(const vector<TopicInfo> &vec) {
    std::shared_ptr<map<string, unordered_set<uint32_t>>> read_ptr  = ReadBufferPtr();
    std::shared_ptr<map<string, unordered_set<uint32_t>>> write_ptr = WriteBufferPtr();

    read_ptr->clear();
    write_ptr->clear();
    last_loaded_vec_.clear();

    // 往读写缓冲都写入相同的数据
    LoadBrokers(vec, read_ptr);
    LoadBrokers(vec, write_ptr);
}

void TopicAppidDBuf::Write(const vector<TopicInfo> &vec) {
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
////////////////////////////////////////////////////////////////////////////////////////////////////
bool TopicAppidDBuf::WriteBufferImpl(std::shared_ptr<map<string, unordered_set<uint32_t>>> write_ptr,
                                     std::shared_ptr<map<string, unordered_set<uint32_t>>> read_ptr, const void *args) {
    // 目标写缓冲区要保持与当前读缓冲区的一致
    if (!(last_loaded_vec_.empty())) {
        LoadBrokers(last_loaded_vec_, write_ptr);
    }

    // 新数据加载到目标写缓冲区
    vector<TopicInfo> *p_vec = (vector<TopicInfo> *)args;
    LoadBrokers(*p_vec, write_ptr);

    // 保存
    last_loaded_vec_ = *p_vec;

    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void TopicAppidDBuf::LoadBrokers(const vector<TopicInfo> &vec,
                                 std::shared_ptr<map<string, unordered_set<uint32_t>>> ptr) {
    for (const auto &iter : vec) {
        if (STATUS_NOR == iter.status) {  // 添加（包括修改）
            // ptr->insert(std::make_pair(iter.topic, iter.app_id));
            (*ptr)[iter.topic] = iter.cluster_id_set;
        } else {  // 删除
            ptr->erase(iter.topic);
        }
    }
}
