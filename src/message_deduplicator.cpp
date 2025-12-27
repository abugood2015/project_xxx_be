// Author: Larry Meng, User, User.

#include "message_deduplicator.h"

#include <butil/logging.h>
#include <string>
#include "xxx/bvar_wrapper.h"
#include "tools/utility.h"

namespace xxx {

MessageDeduplicator::MessageDeduplicator() {}

MessageDeduplicator::~MessageDeduplicator() {}

bool MessageDeduplicator::init(const std::string redis_name, const std::string &redis_key_prefix,
                               uint32_t redis_key_ttl) {
    redis_client_ = xxx::RedisManager::get()->get_instance(redis_name);
    if (redis_client_ == NULL) {
        LOG(ERROR) << "Fail to get redis instance, name=" << redis_name;
        return false;
    }
    redis_key_prefix_ = redis_key_prefix;
    redis_key_ttl_    = redis_key_ttl;
    return true;
}

void MessageDeduplicator::SaveMsgId(uint64_t msg_id) {
    // 高46位为key, 低18位为offset
    std::string key = redis_key_prefix_ + std::to_string(msg_id >> 18);
    uint32_t offset = msg_id & 0x3FFFF;

    brpc::RedisRequest req;
    req.AddCommand("SETBIT %b %d %d", key.c_str(), key.size(), offset, 1);
    req.AddCommand("EXPIRE %b %d", key.c_str(), key.size(), redis_key_ttl_);
    brpc::RedisResponse resp;
    if (!redis_client_->query_redis(req, &resp)) {
        LOG(ERROR) << "fail to setbit redis, key=" << key << ", offset=" << offset;
        return;
    }
}

bool MessageDeduplicator::JudgeMsgId(uint64_t msg_id) {
    // 高46位为key, 低18位为offset
    std::string key = redis_key_prefix_ + std::to_string(msg_id >> 18);
    uint32_t offset = msg_id & 0x3FFFF;

    brpc::RedisRequest req;
    req.AddCommand("GETBIT %b %d", key.c_str(), key.size(), offset);
    brpc::RedisResponse resp;
    if (!redis_client_->query_redis(req, &resp)) {
        LOG(ERROR) << "fail to query redis, key=" << key << ", offset=" << offset;
        return false;
    }

    if (!resp.reply(0).is_integer()) {
        LOG(ERROR) << "redis setbit reply not integer, key=" << key << ", offset=" << offset;
        return false;
    }
    int old_value = resp.reply(0).integer();
    if (old_value == 1) {
        return true;
    }

    return false;
}

}  // namespace xxx
