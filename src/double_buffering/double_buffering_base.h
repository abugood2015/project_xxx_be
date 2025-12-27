// Author: Larry Meng
#pragma once

#include <atomic>
#include <memory>

/**
 * 双缓冲的基类
 * T: 缓冲区保存的具体数据类型
 *
 * 适用于单写多读的场景.
 */
template <typename T>
class DoubleBufferingBase {
 public:
    // 构造与析构
    DoubleBufferingBase() : curr_read_idx_(0) {
        // 创建读写缓冲区
        buffer_arr_[0] = std::make_shared<T>();
        buffer_arr_[1] = std::make_shared<T>();
    }
    virtual ~DoubleBufferingBase() {}

    /**
     * @brief 获取读缓冲指针
     *
     * @returns 读缓冲的共享指针
     */
    std::shared_ptr<T> ReadBufferPtr() { return buffer_arr_[curr_read_idx_]; }

    /**
     * @brief 对缓冲进行写操作
     *
     * @param `args` 参数, 传递给WriteBufferImpl.
     *
     * @returns 0: 成功.
     *         -1: 读线程还在操作目标缓冲区
     *         -2: 写缓冲失败
     */
    int WriteBufer(const void *args);

 protected:
    /**
     * @brief 获取写缓冲指针
     *
     * @returns 写缓冲的共享指针
     */
    std::shared_ptr<T> WriteBufferPtr() { return buffer_arr_[1 - curr_read_idx_]; }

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
    virtual bool WriteBufferImpl(std::shared_ptr<T> write_ptr, std::shared_ptr<T> read_ptr, const void *args) = 0;

    /**
     * @brief 当前的读下标
     *
     * @returns 读下标
     */
    size_t curr_read_idx() { return curr_read_idx_.load(); }

 private:
    // 当前读下标
    std::atomic_size_t curr_read_idx_;
    // 双缓冲
    std::shared_ptr<T> buffer_arr_[2];
};

template <typename T>
int DoubleBufferingBase<T>::WriteBufer(const void *args) {
    // 目标缓冲区的下标
    size_t write_idx = 1 - curr_read_idx_.load();

    // 通过引用次数来判断读线程是否还在操作目标缓冲区
    if (!(buffer_arr_[write_idx].unique())) {  // 读线程还在操作该缓冲区
        return -1;
    }

    // 具体的写操作
    if (!WriteBufferImpl(buffer_arr_[write_idx], buffer_arr_[curr_read_idx_.load()], args)) {
        return -2;
    }

    // 原子交换读写缓冲区的下标
    curr_read_idx_ = write_idx;

    return 0;
}

