// Author: Meng
#pragma once

#include <memory>
#include <set>
#include <unordered_set>
#include <string>
#include <vector>

#include <boost/chrono.hpp>
#include <boost/thread/thread.hpp>

#include "global.h"
#include "tools/my_singleton.h"
#include "double_buffering_base.h"
#include "xxxlive_faker/xxxlive_faker_object.h"

using xxxlive_faker::User;
using std::string;
using std::unordered_set;
using std::vector;

// dbuf = double_buffer
namespace dbuf {

/**
 * @brief 双缓冲中的数据项: 虚假用户uid
 */
using xxxLiveFakeUserDBufItem = unordered_set<uint64_t>;

/**
 * xxxLive虚假用户的双缓冲.
 */
class xxxLiveFakeUserDBuf : public DoubleBufferingBase<xxxLiveFakeUserDBufItem> {
 public:
    // 构造与析构
    xxxLiveFakeUserDBuf() {}
    virtual ~xxxLiveFakeUserDBuf() {}

    /**
     * @brief 初始化
     *
     * @param `vec` 要加载的数据
     */
    void Init(const vector<User> &vec);

    /**
     * @brief 写入有变动的数据
     * 由定时线程调用.
     *
     * @param `vec` 要加载的数据
     */
    void Write(const vector<User> &vec);

    /**
     * @brief 判断
     *
     * @param `uid` 目标用户
     *
     * @returns true: 目标用户是虚拟用户.
     *         false: 目标用户非虚拟用户.
     */
    bool JudgeExist(uint64_t uid) {
        // 读缓冲智能指针, 作用域须在整个函数内以便"阻碍"当前读缓冲区被交换.
        std::shared_ptr<xxxLiveFakeUserDBufItem> ptr = ReadBufferPtr();
        // 查找
        auto search = ptr->find(uid);
        // 不存在
        if (ptr->end() == search) {
            return false;
        }
        return true;
    }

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
    virtual bool WriteBufferImpl(std::shared_ptr<xxxLiveFakeUserDBufItem> write_ptr,
                                 std::shared_ptr<xxxLiveFakeUserDBufItem> read_ptr, const void *args);

 private:
    /**
     * @brief 加载数据到某个buffer的具体实现
     *
     * @param `vec` 要加载的数据
     * @param `ptr` 目标缓冲区
     *
     */
    void LoadBuf(const vector<User> &vec, std::shared_ptr<xxxLiveFakeUserDBufItem> ptr);

 private:
    // 上次加载的数据
    vector<User> last_loaded_vec_;

    // 缓冲区切换时的等待时间, 单位毫秒.
    static const int kSwitchBufferWaitTime = 700;
};

}  // namespace dbuf
