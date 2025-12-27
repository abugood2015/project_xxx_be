// Author: Meng
#pragma once

#include <pthread.h>
#include <boost/core/noncopyable.hpp>

/**
 * 利用pthread_once()实现的单例模式：
 * 在整个声明周期中，该方法只执行一次，从而实现一种线程安全的单例模式。
 *
 * 用法：
 * MySingleton<Xxx>::instance().xxx();
 * 其中，
 * Xxx是具体的类名，xxx是具体的函数名。
 */
template <typename T>
class MySingleton : boost::noncopyable {
 public:
    static T& instance() {
        pthread_once(&ponce_, &MySingleton::init);
        return *value_;
    }

 private:
    MySingleton();
    ~MySingleton();
    static void init() { value_ = new T(); }

 private:
    static pthread_once_t ponce_;
    static T* value_;
};

// 必须在头文件中定义static 变量
template <typename T>
pthread_once_t MySingleton<T>::ponce_ = PTHREAD_ONCE_INIT;
template <typename T>
T* MySingleton<T>::value_ = NULL;
