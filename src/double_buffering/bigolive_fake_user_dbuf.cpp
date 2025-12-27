// Author: Meng

#include "xxxlive_fake_user_dbuf.h"

namespace dbuf {

void xxxLiveFakeUserDBuf::Init(const vector<User> &vec) {
    std::shared_ptr<xxxLiveFakeUserDBufItem> read_ptr  = ReadBufferPtr();
    std::shared_ptr<xxxLiveFakeUserDBufItem> write_ptr = WriteBufferPtr();

    const uint32_t kFakerMaxNum = MySingleton<global::Global>::instance().WechatQunRobotConf().faker_max_num();
    read_ptr->reserve(kFakerMaxNum);
    write_ptr->reserve(kFakerMaxNum);
    last_loaded_vec_.reserve(kFakerMaxNum);

    read_ptr->clear();
    write_ptr->clear();
    last_loaded_vec_.clear();

    // 往读写缓冲都写入相同的数据
    LoadBuf(vec, read_ptr);
    LoadBuf(vec, write_ptr);
}

void xxxLiveFakeUserDBuf::Write(const vector<User> &vec) {
    while (true) {
        int ret = WriteBufer(&vec);
        if (0 != ret) {  // 等待
            boost::this_thread::sleep_for(boost::chrono::milliseconds(kSwitchBufferWaitTime));
            continue;
        }
        break;
    }
}
////////////////////////////////////////////////////////////////////////////////////////////////////
bool xxxLiveFakeUserDBuf::WriteBufferImpl(std::shared_ptr<xxxLiveFakeUserDBufItem> write_ptr,
                                           std::shared_ptr<xxxLiveFakeUserDBufItem> read_ptr, const void *args) {
    // 目标写缓冲区要保持与当前读缓冲区的一致
    if (!(last_loaded_vec_.empty())) {
        LoadBuf(last_loaded_vec_, write_ptr);
    }

    // 新数据加载到目标写缓冲区
    vector<User> *p_vec = (vector<User> *)args;
    LoadBuf(*p_vec, write_ptr);

    // 保存
    last_loaded_vec_ = *p_vec;

    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void xxxLiveFakeUserDBuf::LoadBuf(const vector<User> &vec, std::shared_ptr<xxxLiveFakeUserDBufItem> ptr) {
    for (const auto &iter : vec) {
        if (xxxlive_faker::STATUS_NOR == iter.status) {  // 添加
            ptr->insert(iter.uid);
        } else {  // 删除
            ptr->erase(iter.uid);
        }
    }
}

}  // namespace dbuf
