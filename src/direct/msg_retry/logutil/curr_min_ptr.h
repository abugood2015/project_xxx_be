// Author: Larry Meng
//
// curr_min_ptr的管理.
// curr_min_ptr是ptr集合的最小值.

#ifndef xxx_LOGUTIL_CURR_MIN_PTR_H_
#define xxx_LOGUTIL_CURR_MIN_PTR_H_

#include <string>
#include <boost/noncopyable.hpp>
#include <boost/atomic.hpp>

#include "logutil/posix_file.h"
#include "logutil/status.h"
#include "logutil/util.h"

namespace logutil {

class CurrMinPtr : boost::noncopyable {
 public:
    CurrMinPtr();
    ~CurrMinPtr();

    /**
     * @brief 初始化
     *
     * @param [dir]: 文件目录
     * @param [cb]: 日志回调函数
     */
    void Init(const std::string &dir, const LogCallback &cb);

    /**
     * @brief 保存
     *
     * @param [min_ptr]: 当前最小ptr
     *
     * @return 表明成功与否
     */
    Status Save(uint64_t min_ptr);

    /**
     * @brief 获取当前保存的min_ptr
     *
     * @return curr_min_ptr
     */
    uint64_t Get() { return curr_min_ptr_.load(); }

 private:
    // 从文件读取min_ptr的值
    Status Read(const std::string filename, uint64_t *p_ptr);

 private:
    std::string dir_;                      // 目录
    boost::atomic_uint64_t curr_min_ptr_;  // 原子类型
    static const int kBufSize = 80;

    static const char *kFileName;  // 文件名
    static const char *kBackupFileName;  // 备份的文件名(防止中途写入挂掉)

    // 日志回调函数
    LogCallback log_cb_;
    static const int kMaxLogSize = 300;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_CURR_MIN_PTR_H_

