// Author: LarryMeng, User
#pragma once

#include <atomic>
#include <string>
#include <memory>
#include <vector>

#include <boost/atomic.hpp>
#include <boost/smart_ptr/make_unique.hpp>

#include "file_cache.h"

using std::string;
using std::vector;

/**
 * 读写分离的文件缓存类
 *
 * 当读写不是同一文件时，读操作不用加锁。
 * 降低单个文件的大小，提高读写操作的并发度。
 */
class ReadWriteDetachFileCaches {
 public:
    // 构造与析构
    ReadWriteDetachFileCaches();
    ~ReadWriteDetachFileCaches();

    /**
     * @brief 初始化
     *
     * @param `dir`           数据目录
     * @param `prefix`        文件名前缀
     * @param `max_file_size` 单个文件的最大值, 单位字节.
     * @param `write_memory_threshold` 读写同一文件相差小于该阈值时写操作直接保存在内存缓冲区, 单位字节.
     */
    bool Init(const string &dir, const string &prefix, uint64_t max_file_size, uint64_t write_memory_threshold);

    /**
     * @brief 添加数据
     *
     * @param `ptr` 数据的起始地址
     * @param `len` 数据的长度
     *
     * @return 成功与否
     */
    bool Append(const void *ptr, int len);

    /**
     * @brief 批量读取数据
     *
     * @param `p_vec` 数组, 保存每条读取到的数据.
     * @param `batch_size` 次数
     *
     * @return 成功读取的条数
     *         如果小于 `batch_size` 说明没有数据可读了.
     */
    int BatchRead(vector<string> *p_vec, int batch_size);

    /**
     * @brief 计算当前缓存文件的大小
     *
     * @return 大小
     */
    uint64_t GetSize() const { return curr_cache_size_; }

    /**
     * @brief 进程退出
     *
     * @return true
     */
    bool Quit() const { return true; }

    /**
     * @brief 是否存在缓存文件
     *
     * @return true: 存在
     */
    bool DataInFiles() const { return curr_cache_size_ > 0; }

    /**
     * @brief 保存读文件指针到磁盘(定时线程调用)
     *
     */
    void DumpReadFilePtr();

    /**
     * @brief 是否存可写内存缓存了
     *
     * @return true: 可写
     */
    bool CanWriteMemory() { return b_write_memory_; }

 private:
    /**
     * @brief 从缓存文件的数据目录获取最小和最大文件号
     *
     */
    void CacheFileInit();

    /**
     * @brief 根据文件号获取完整路径的文件名
     *
     * @param `fileno` 文件号
     *
     * @returns 带完整路径的文件名
     */
    std::string ConstructFullFileName(uint64_t fileno) {
        char name[300];
        snprintf(name, sizeof(name), "/%s.%lu", kPrefix.c_str(), fileno);
        return kDir + name;
    }

    /**
     * @brief 根据文件号打开文件
     *
     * @param `fileno` 文件号
     *
     * @returns 文件句柄(智能指针)
     */
    std::unique_ptr<FileCache> OpenFile(uint64_t fileno);

    /**
     * @brief 读取单条记录
     *
     * @param `fp` 目标文件句柄
     * @param `p_record` 保存读取到的记录
     *
     * @returns >0: 成功读取到的数据大小
     *         ==0: 无数据可读
     *          -1: 失败
     */
    int SingleRead(FileCache *fp, string *p_record);

 private:
    /**
     * 文件指针
     */
    struct FilePtr {
        uint64_t fileno;  // 文件号
        uint64_t offset;  // 读偏移
        FilePtr() : fileno(0), offset(0) {}
        FilePtr(uint32_t _fileno, int32_t _offset) : fileno(_fileno), offset(_offset) {}
    };

    /**
     * @brief 从磁盘加载读文件指针(初始化时调用)
     *
     * @param `p_ptr` 保存文件指针信息
     *
     * @returns true: 磁盘文件存在且能成功解析.
     *         false: 其它情况
     */
    bool LoadReadFilePtr(FilePtr *p_ptr);

 private:
    const string kDir;
    const string kPrefix;
    const pfs_int64 kMaxFileSize;

    // 当前的读写文件号
    // std::atomic<uint64_t> curr_read_fileno_;
    boost::atomic<FilePtr> curr_read_ptr_;
    std::atomic<uint64_t> curr_write_fileno_;

    // 当前的读写文件句柄
    std::unique_ptr<FileCache> curr_read_fp_;
    std::unique_ptr<FileCache> curr_write_fp_;

    // 当前缓存数据的大小, 单位字节.
    std::atomic<uint64_t> curr_cache_size_;

    // 写文件时加锁(多bthrad)
    // 读文件时如果读写同一文件需要加锁
    pthread_rwlock_t rwlock_;
    // 写操作是否直接写内存缓存
    std::atomic<bool> b_write_memory_;

    // 存储读文件指针的磁盘文件名(不带路径)
    static const char *kReadFilePtrDiskFilename;
    // 带路径的完整文件名
    const string kReadFilePtrFullDiskFilename;

    // 读写同一文件相差小于该阈值时写操作直接保存在内存缓冲区, 单位字节.
    const pfs_int64 kWriteMemoryThreshold;
};

