// Author: Larry Meng

#include "logutil/reader.h"

namespace logutil {

// 在声明纯虚析构函数时, 不要忘了同时还要定义它!
// 否则会报错: 未定义的引用.
// 这是因为, 析构函数、构造函数和其他内部函数不一样,
// 在调用时编译器需要产生一个调用链. 也就是,
// Derived的析构函数里面隐含调用了Base的析构函数. 如果缺少~Base()的函数体,
// 当然会出现错误.
Reader::~Reader() {}

}  // namespace logutil
