// Author: Meng
#pragma once

namespace xxxlive_faker {

/**
 * xxxLive虚假用户
 */
struct User {
    uint64_t uid;  // 虚假用户uid
    int status;    // 状态
};

// 状态的枚举
enum StatusEnum {
    STATUS_NOR = 0,  // 正常
    STATUS_DEL = 1,  // 删除
};

}  // namespace xxxlive_faker
