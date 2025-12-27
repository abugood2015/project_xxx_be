// Author: LarryMeng, User, User, User.
#pragma once

#include <errno.h>
#include <assert.h>
#include <string.h>
#include <string>

#include "pfs.h"
#include "dybuf.h"

// 类说明：
// 文件缓存，提供对单个文件缓存相应的存取功能，最大的文件大小不超4G
// 文件格式设计，文件的最前4字节用于存储目前文件的读取的偏移量(当前不再使用头4个字节)
// 之后为各数据项，每一个数据项前4字节存储数据记录的大小，之后再存放实际的数据
class FileCache {
 public:
    FileCache() : _handle(PFS_INVALID_HANDLE), _seq(0), _read_offset(0), _valid_length(0), b_auto_deleted_(true) {}
    explicit FileCache(bool auto_deleted)
        : _handle(PFS_INVALID_HANDLE), _seq(0), _read_offset(0), _valid_length(0), b_auto_deleted_(auto_deleted) {}

    ~FileCache() {
        if (PFS_VALID_HANDLE_P(_handle)) {
            pfs_close(_handle);
            if (_valid_length == 0) {
                Path path;
                path.assign_mbs(_fn.c_str());
                pfs_unlink(path);
            }
        }
    }

    bool init(const Path& path, const int createfile);
    bool append(const void* ptr, unsigned int len);
    int read_pkg();
    bool drop_pkg();
    bool backup_file();
    unsigned int get_valid_length() { return _valid_length; }
    unsigned int get_seq() const { return _seq; }
    void set_seq(unsigned int seq) { _seq = seq; }
    pfs_int64 get_file_size();
    char* get_pkg_buf() { return _pkg.get_buf(); }
    int get_pkg_size() { return _pkg.get_size(); }

    // 获取当前的读偏移
    unsigned int get_read_offset() const { return _read_offset; }
    // 设置读偏移
    void set_read_offset(unsigned int offset) { _read_offset = offset; }
    // 获取文件句柄
    int get_handle() const { return _handle; }

 private:
    void calculate_valid_length();

 private:
    std::string _fn;
    file_handle_type _handle;
    unsigned int _seq;
    unsigned int _read_offset;
    DyBuf _pkg;
    unsigned int _valid_length;

    // 用于控制是否删除文件
    bool b_auto_deleted_;
};

