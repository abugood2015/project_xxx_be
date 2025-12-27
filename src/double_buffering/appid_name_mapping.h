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
 * appid和app_name的映射.
 *
 * 双缓冲里的item是个map, 其中key是appid, value是app_name.
 */
using AppidNameMappingItem = unordered_map<uint32_t, string>;
class AppidNameMapping : public DoubleBufferingBase<AppidNameMappingItem> {
 public:
    /**
     * 数据项
     */
    struct MappingItem {
        string app_name;  // app_name
        uint32_t app_id;  // app_id
    };

 public:
    // 构造与析构
    AppidNameMapping();
    virtual ~AppidNameMapping();

    /**
     * @brief 初始化
     *
     * @param `vec` 要加载的数据
     *
     */
    void Init(const vector<MappingItem> &vec);

    /**
     * @brief 写入操作的封装
     *
     * @param `vec` 要加载的数据
     *
     */
    void Write(const vector<MappingItem> &vec);

    /**
     * @brief 获取app_name
     *
     * @param `app_id`    目标app_id
     * @param `p_existed` app_id是否存在? true-存在. false-不存在.
     *
     * @returns app_name
     */
    string GetAppName(uint32_t app_id, bool *p_existed);

    /**
     * @brief 判断app_id是否存在
     *
     * @param `app_id` 目标app_id
     *
     * @returns True: 存在.
     *         False: 不存在.
     */
    bool JudgeExist(uint32_t app_id);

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
    virtual bool WriteBufferImpl(std::shared_ptr<AppidNameMappingItem> write_ptr,
                                 std::shared_ptr<AppidNameMappingItem> read_ptr, const void *args);

 private:
    /**
     * @brief 加载数据到某个buffer的具体实现
     *
     * @param `vec` 要加载的数据
     * @param `ptr` 目标缓冲区
     *
     */
    void LoadData(const vector<MappingItem> &vec, std::shared_ptr<AppidNameMappingItem> ptr);

 private:
    // 未配置app_id对应的app_name
    const string kDefaultAppName;

    // 上次加载的数据
    vector<MappingItem> last_loaded_vec_;
};

