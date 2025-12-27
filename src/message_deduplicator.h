// Author: LarryMeng, User, User, User.
#pragma once

#include <xxx/db/redis/redis_client.h>
#include <memory>
#include <string>

namespace xxx {

class MessageDeduplicator {
 public:
    MessageDeduplicator();
    ~MessageDeduplicator();
    bool init(const std::string redis_name, const std::string &redis_key_prefix, uint32_t redis_key_ttl);

    /**
     * @brief 保存消息id
     *
     * @param `msg_id` 消息id
     */
    void SaveMsgId(uint64_t msg_id);

    /**
     * @brief 判断消息id是否重复
     *
     * @param `msg_id` 消息id
     *
     * @returns true: 重复
     *         false: 没有重复
     */
    bool JudgeMsgId(uint64_t msg_id);

 private:
    std::string redis_key_prefix_;
    uint32_t redis_key_ttl_;
    std::shared_ptr<xxx::RedisClient> redis_client_;
};

}  // namespace xxx
