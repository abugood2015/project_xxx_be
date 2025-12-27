// Author: Meng
#pragma once

#include <atomic>
#include <cstdint>
#include <ctime>
#include <string>

#include "server_config.pb.h"

using std::string;

/**
 * 入口处随机丢弃的封装处理。
 * 作为单例使用。
 */
class EntranceRandomDiscard {
 public:
    // 构造与析构
    EntranceRandomDiscard()
        : entrance_random_discard_mode_(0)
        , entrance_random_discard_default_ratio_(0)
        , rand_seed_((unsigned int)time(0)) {}
    ~EntranceRandomDiscard() {}

    /**
     * @brief 初始化
     *
     * @param `conf` 配置
     */
    void Init(const xxx::pb3::xxxHttpBackendConf &conf) {
        entrance_random_discard_mode_          = conf.service_conf().entrance_random_discard_mode();
        entrance_random_discard_default_ratio_ = conf.service_conf().entrance_random_discard_default_ratio();

        ratio_      = entrance_random_discard_default_ratio_;
        full_topic_ = string(kTopicPrefix) + std::to_string(entrance_random_discard_mode_);
    }

    /**
     * @brief 开关是否打开
     *
     * @returns true: 打开
     *         false: 关闭
     */
    bool Switch() { return entrance_random_discard_mode_ > 0 ? true : false; }

    /**
     * @brief 丢弃数据表里与模式值匹配的完整topic名称
     *
     * @returns topic
     */
    const char *FullTopic() { return full_topic_.c_str(); }

    /**
     * @brief 设置比例，由线程(EventConfigManager::load())定时从数据库获取并设置。
     *
     * @param `value` 新值
     */
    void SetRatio(uint32_t value) {
        if (value > 100) {
            ratio_ = 100;
        } else {
            ratio_ = value;
        }
    }

    /**
     * @brief 随机过滤，在入口处调用。
     *
     * @returns true: 过滤
     *         false: 通过
     */
    bool RandomFilter() {
        // 范围[1, 101)的整型, 即 1 <= x <= 100.
        return (rand_r(&rand_seed_) % 100 + 1) <= ratio_ ? true : false;
    }

 private:
    // 丢弃的开关与模式值
    uint32_t entrance_random_discard_mode_;
    // 默认的随机丢弃比例
    uint32_t entrance_random_discard_default_ratio_;
    // 数据库配置的随机丢弃比例（可动态修改）
    std::atomic<uint32_t> ratio_;

    // 丢弃数据表里与模式值匹配的完整topic名称
    string full_topic_;

    // 随机数的种子
    unsigned int rand_seed_;

 public:
    // 数据表里app_id的固定值
    static const int kAppId = 0;
    // 数据表里topic的固定前缀，完整的topic名称由固定前缀+模式值组成。
    static const char *kTopicPrefix;
    // 数据表里状态为0时的记录才是有效的。
    static const int kNormalStatus = 0;
};

