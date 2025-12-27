// Author: Larry Meng
#pragma once

#include <memory>
#include <set>
#include <unordered_map>
#include <string>
#include <vector>

#include "double_buffering_base.h"

using std::string;
using std::unordered_map;
using std::vector;

/**
 * 支持 App + Topic + Region(国家) 三个维度随机丢弃消息
 * 双缓冲里的item是个map, 其中key是app_id, value又是一个map:
 *   其中, key是topic, value是又是一个map:
 *       其中, key是region, value是丢弃比例.
 */
using FilterLogItem = unordered_map<uint32_t, unordered_map<string, unordered_map<string, int>>>;
class FilterLog : public DoubleBufferingBase<FilterLogItem> {
 public:
    /**
     * 过滤信息
     */
    struct FilterInfo {
        uint32_t app_id;  //
        string topic;     // 目标话题
        string region;    // 国家
        int ratio;        // 丢弃比例, 范围[0, 100], 其中0表示不丢弃, 100表示全部丢弃.
        int status;       // 状态, 0表示正常, 1表示删除.
    };

 public:
    // 构造与析构
    FilterLog();
    virtual ~FilterLog();

    // 设置和获取是否启用功能
    void SetEnable(bool enable) { enable_ = enable; }
    bool IsEnable() const { return enable_; }

    /**
     * @brief 初始化
     *
     * @param `vec` 要加载的数据
     *
     */
    void Init(const vector<FilterInfo> &vec);

    /**
     * @brief 写入操作的封装
     *
     * @param `vec` 要加载的数据
     *
     */
    void Write(const vector<FilterInfo> &vec);

    /**
     * @brief 判断是否要过滤
     *
     * @param `app_id`
     * @param `topic`
     * @param `region`
     *
     * @returns true: 要过滤.
     *         false: 不过滤.
     */
    bool JudgeFilter(uint32_t app_id, const string &topic, const string &region);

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
    virtual bool WriteBufferImpl(std::shared_ptr<FilterLogItem> write_ptr, std::shared_ptr<FilterLogItem> read_ptr,
                                 const void *args);

 private:
    /**
     * @brief 加载数据到某个buffer的具体实现
     *
     * @param `vec` 要加载的数据
     * @param `ptr` 目标缓冲区
     *
     */
    void LoadData(const vector<FilterInfo> &vec, std::shared_ptr<FilterLogItem> ptr);

 private:
    // 是否启用功能
    bool enable_;

    // 状态的枚举
    enum StatusEnum {
        STATUS_NOR = 0,  // 正常
        STATUS_DEL = 1,  // 删除
    };

    // 上次加载的数据
    vector<FilterInfo> last_loaded_vec_;

    // 随机数的种子
    unsigned int rand_seed_;

    // 不区分国家
    static const char *kAllRegion;
};

