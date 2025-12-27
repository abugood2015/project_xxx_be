// Author: Larry Meng
//
// 底层文件的操作, 不关心数据的格式, 也不保证线程安全.
// 更关注 Low IO access.

#ifndef xxx_LOGUTIL_POSIX_FILE_H_
#define xxx_LOGUTIL_POSIX_FILE_H_

#include <string>
#include <vector>

#include "logutil/slice.h"
#include "logutil/status.h"

namespace logutil {

class PosixFile {
 public:
    /**
     * @brief 以追加的方式打开文件
     *
     * @param [filename]: 要打开的文件名
     * @param [p_fd]: 保存得到的fd
     *
     * @return 用于判断是否成功
     */
    static Status AppendOpen(const std::string& filename, int* p_fd);

    /**
     * @brief 以截断的方式打开文件
     *
     * @param [filename]: 要打开的文件名
     * @param [p_fd]: 保存得到的fd
     *
     * @return 用于判断是否成功
     */
    static Status TruncOpen(const std::string& filename, int* p_fd);

    /**
     * @brief 以只读的方式打开文件
     *
     * @param [filename]: 要打开的文件名
     * @param [p_fd]: 保存得到的fd
     *
     * @return 用于判断是否成功
     */
    static Status ReadOpen(const std::string& filename, int* p_fd);

    // Returns true iff the named file exists.
    static bool FileExists(const std::string& filename);

    // Store in *result the names of the children of the specified directory.
    // The names are relative to "dir".
    // Original contents of *results are dropped.
    static Status GetChildren(const std::string& dir,
                              std::vector<std::string>* result);

    // Delete the named file.
    static Status DeleteFile(const std::string& filename);

    // 判断目录是否存在
    static bool DirExists(const std::string& directory_path);

    // Create the specified directory.
    static Status CreateDir(const std::string& dirname);

    // Delete the specified directory.
    // 目录要求是空的!
    // 可以考虑: boost::filesystem::remove_all
    static Status DeleteDir(const std::string& dirname);

    // return the size of filename
    static uint64_t GetFileSize(const std::string& filename);

    // Rename file src to target.
    static Status RenameFile(const std::string& src, const std::string& target);

 public:
    // 传入文件名和fd进行构造
    PosixFile(std::string filename, int fd);
    ~PosixFile();

    // Append data to the end of the file
    // 此时可能数据还在应用层的缓冲区
    Status Append(const Slice& data);

    // 将应用层缓存区的数据刷到系统内核的缓存(Page Cache)
    Status Flush();

    // 将系统内核的缓存(Page Cache)同步到物理上的磁盘(即使系统崩溃数据还能保存).
    Status Sync();

    // Read up to "n" bytes from the file.  "scratch[0..n-1]" may be
    // written by this routine.  Sets "*result" to the data that was
    // read (including if fewer than "n" bytes were successfully read).
    // May set "*result" to point at data in "scratch[0..n-1]", so
    // "scratch[0..n-1]" must be live when "*result" is used.
    // If an error was encountered, returns a non-OK status.
    //
    // REQUIRES: External synchronization
    // 最多读取n个字节的数据
    Status SequentialRead(size_t n, Slice* result, char* scratch);

    // Skip "n" bytes from the file. This is guaranteed to be no
    // slower that reading the same data, but may be faster.
    //
    // If end of file is reached, skipping will stop at the end of the
    // file, and Skip will return OK.
    //
    // REQUIRES: External synchronization
    // 从当前位置开始跳跃
    Status Skip(uint64_t n);
    // 从头开始跳跃
    Status SkipFirst(uint64_t n);

    // close file
    Status Close();

    uint64_t file_size() { return GetFileSize(filename_); }

 private:
    Status FlushBuffer();
    Status WriteUnbuffered(const char* data, size_t size);

 private:
    // 禁止拷贝
    PosixFile(const PosixFile&);
    // 禁止赋值
    PosixFile& operator=(const PosixFile);

 protected:
    const std::string filename_;
    int fd_;

    // 应用层缓存区的长度: 64KB.
    static const size_t kWritableFileBufferSize = 65536;
    // buf_[0, pos_ - 1] contains data to be written to fd_.
    char buf_[kWritableFileBufferSize];
    size_t pos_;
};

}  // namespace logutil

#endif  // xxx_LOGUTIL_POSIX_FILE_H_
