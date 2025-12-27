// Author: Larry Meng
//
// 线程安全的单例, 来自muduo.
// 使用: logutil::Singleton<Foo>::instance().XXX();
// 或者: Foo& foo = Singleton<Foo>::instance();

#ifndef xxx_LOGUTIL_SINGLETON_H_
#define xxx_LOGUTIL_SINGLETON_H_

#include <assert.h>
#include <stdlib.h>  // atexit
#include <pthread.h>

#include <boost/noncopyable.hpp>

namespace logutil {

namespace detail {

// This doesn't detect inherited member functions!
// http://stackoverflow.com/questions/1966362/sfinae-to-check-for-inherited-member-functions
template <typename T>
struct has_no_destroy {
    template <typename C>
    static char test(decltype(&C::no_destroy));
    template <typename C>
    static int32_t test(...);
    const static bool value = sizeof(test<T>(0)) == 1;  // NOLINT
};
}  // namespace detail

template <typename T>
class Singleton : boost::noncopyable {
 public:
    // 得到对象
    static T& instance() {
        // 利用pthread_once只构造一次对象
        pthread_once(&ponce_, &Singleton::init);
        assert(value_ != NULL);
        return *value_;
    }

 private:
    Singleton();
    ~Singleton();

    // 初始化该类
    static void init() {
        value_ = new T();
        if (!detail::has_no_destroy<T>::value) {
            // 登记atexit时调用的销毁函数, 防止内存泄漏.
            ::atexit(destroy);
        }
    }

    static void destroy() {
        typedef char T_must_be_complete_type[sizeof(T) == 0 ? -1 : 1];
        T_must_be_complete_type dummy;
        (void)dummy;

        delete value_;
        value_ = NULL;
    }

 private:
    static pthread_once_t ponce_;
    static T* value_;
};

template <typename T>
pthread_once_t Singleton<T>::ponce_ = PTHREAD_ONCE_INIT;

template <typename T>
T* Singleton<T>::value_ = NULL;

}  // namespace logutil

#endif  // xxx_LOGUTIL_SINGLETON_H_

