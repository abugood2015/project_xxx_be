// Author: Larry Meng

#include "appid_name_mapping.h"

#include <chrono>  // NOLINT
#include <thread>  // NOLINT

AppidNameMapping::AppidNameMapping() : kDefaultAppName("default") {}

AppidNameMapping::~AppidNameMapping() {}
////////////////////////////////////////////////////////////////////////////////////////////////////
void AppidNameMapping::Init(const vector<MappingItem> &vec) {
    std::shared_ptr<AppidNameMappingItem> read_ptr  = ReadBufferPtr();
    std::shared_ptr<AppidNameMappingItem> write_ptr = WriteBufferPtr();

    read_ptr->reserve(3000);
    write_ptr->reserve(3000);

    read_ptr->clear();
    write_ptr->clear();
    last_loaded_vec_.clear();

    // 往读写缓冲都写入相同的数据
    LoadData(vec, read_ptr);
    LoadData(vec, write_ptr);
}

void AppidNameMapping::Write(const vector<MappingItem> &vec) {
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

string AppidNameMapping::GetAppName(uint32_t app_id, bool *p_existed) {
    *p_existed = true;
    // 读缓冲智能指针, 作用域须在整个函数内以便"阻碍"当前读缓冲区被交换.
    std::shared_ptr<AppidNameMappingItem> ptr = ReadBufferPtr();

    auto search = ptr->find(app_id);
    if (ptr->end() != search) {  // app_id存在
        return search->second;
    }
    *p_existed = false;
    // app_id没有配置
    return kDefaultAppName;
}

bool AppidNameMapping::JudgeExist(uint32_t app_id) {
    // 读缓冲智能指针, 作用域须在整个函数内以便"阻碍"当前读缓冲区被交换.
    std::shared_ptr<AppidNameMappingItem> ptr = ReadBufferPtr();

    if (ptr->end() != ptr->find(app_id)) {  // app_id存在
        return true;
    }
    // app_id没有配置
    return false;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
bool AppidNameMapping::WriteBufferImpl(std::shared_ptr<AppidNameMappingItem> write_ptr,
                                       std::shared_ptr<AppidNameMappingItem> read_ptr, const void *args) {
    // 目标写缓冲区要保持与当前读缓冲区的一致
    if (!(last_loaded_vec_.empty())) {
        LoadData(last_loaded_vec_, write_ptr);
    }

    // 新数据加载到目标写缓冲区
    vector<MappingItem> *p_vec = (vector<MappingItem> *)args;
    LoadData(*p_vec, write_ptr);

    // 保存
    last_loaded_vec_ = *p_vec;

    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void AppidNameMapping::LoadData(const vector<MappingItem> &vec, std::shared_ptr<AppidNameMappingItem> ptr) {
    for (const auto &iter : vec) {
        (*ptr)[iter.app_id] = iter.app_name;
    }
}
