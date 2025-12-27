// Author: user
#pragma once

#include <memory>
#include <set>
#include <map>
#include <unordered_set>
#include <string>
#include <vector>

#include "double_buffering_base.h"

using std::map;
using std::string;
using std::unordered_set;
using std::vector;

/**
 * 从数据库获取/加载topic-appid集群的信息
 * buffer的item是个map, 其中key是topic, value是app_id的集合.
 */
class TopicAppidDBuf : public DoubleBufferingBase<map<string, unordered_set<uint32_t>>> {
 public:
    /**
     * 话题信息
     */
    struct TopicInfo {
        string topic;  // 目标话题
        // uint32_t app_id;  // 对应的项目id
        unordered_set<uint32_t> cluster_id_set;
        int status;  // 状态
    };

 public:
    // 构造与析构
    TopicAppidDBuf();
    virtual ~TopicAppidDBuf();

    // 设置和获取是否启用kafka多集群发送功能
    void SetEnable(bool enable) { enable_ = enable; }
    bool IsEnable() const { return enable_; }

    /**
     * @brief 初始化
     *
     * @param `vec` 要加载的数据
     *
     */
    void Init(const vector<TopicInfo> &vec);

    /**
     * @brief 写入操作的封装
     *
     * @param `vec` 要加载的数据
     *
     */
    void Write(const vector<TopicInfo> &vec);

 protected:
    /**
     * @brief 写缓冲的具体处理
     * 纯虚函数, 需要子类实现.
     *
     * @param `write_ptr` 要写入的目标缓冲区
     * @param `read_ptr`  当前读取的缓冲区
     * @param `args`      参数, 由WriteBufer传入.
     *
     * @returns 成功与否, 如果失败则基类不会切换读写缓冲.
     */
    virtual bool WriteBufferImpl(std::shared_ptr<map<string, unordered_set<uint32_t>>> write_ptr,
                                 std::shared_ptr<map<string, unordered_set<uint32_t>>> read_ptr, const void *args);

 private:
    /**
     * @brief 加载数据到某个buffer的具体实现
     *
     * @param `vec` 要加载的数据
     * @param `ptr` 目标缓冲区
     *
     */
    void LoadBrokers(const vector<TopicInfo> &vec, std::shared_ptr<map<string, unordered_set<uint32_t>>> ptr);

 private:
    // 状态的枚举
    enum StatusEnum {
        STATUS_NOR = 0,  // 正常
        STATUS_DEL = 1,  // 删除
    };

    // 是否启用
    bool enable_;

    // 上次加载的数据
    vector<TopicInfo> last_loaded_vec_;
};
