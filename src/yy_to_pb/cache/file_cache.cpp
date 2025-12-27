// Author: LarryMeng, User, User, User.

#include "file_cache.h"
#include <butil/logging.h>

#define MAX_RECORD_LENGTH 8 * 1024 * 1024  // 定义每条记录最大长度，避免读取时超限引起进程崩溃

// 计算filecache有效数据长度
void FileCache::calculate_valid_length() {
    if (PFS_VALID_HANDLE_P(_handle)) {
        pfs_int64 size = pfs_get_file_size(_handle);
        if (size < 0) {
            LOG(ERROR) << "FileCache::calculate_valid_length: get file size `" << _fn
                       << "' failed, msg:" << strerror(errno);
            _valid_length = 0;
            return;
        }

        // 有效数据长度为文件大小减去目前读取的偏移量
        if (size >= _read_offset)
            _valid_length = size - _read_offset;
        else
            _valid_length = 0;
    }
}

// 初始化filecache，createfile为1是需创建文件
bool FileCache::init(const Path &path, const int createfile) {
    if (path.name == NULL) return false;

    {
        char *tmp;
        int len;
        if (path.get_mbs(&tmp, &len)) {
            if (tmp) {
                _fn = tmp;
                free(tmp);
            }
        }
    }

    if (PFS_VALID_HANDLE_P(_handle)) {
        pfs_close(_handle);
        _handle = PFS_INVALID_HANDLE;
    }

    if (createfile == 0) {
        // 读取模式创建句柄
        _handle = pfs_open(path, POM_READWRITE);
        if (!PFS_VALID_HANDLE_P(_handle)) {
            LOG(ERROR) << "FileCache::init: open `" << _fn << "' failed: " << strerror(errno);
            return false;
        }

        // 获取文件大小，小于4字节的不是有效cachefile文件
        pfs_int64 size = pfs_get_file_size(_handle);

        if (size < 4) {
            LOG(ERROR) << "FileCache::init: invalid size " << size << "%u in cache file " << _fn;
            return false;
        }

        // 读取前4字节数据来初始化offset
        unsigned char b[4];
        if (pfs_read(_handle, b, 4) == 4) {
            _read_offset = *(unsigned int *)b;
            if (_read_offset > (unsigned int)size) {
                LOG(ERROR) << "FileCache::init: read offset (" << _read_offset << ") > file size (" << size << ")";
                return false;
            }
        } else {
            LOG(ERROR) << "FileCache::init: read `" << _fn << "' read_offset failed:" << strerror(errno);
            return false;
        }
    } else {
        // 创建file
        _handle = pfs_open(path, POM_READWRITE | POM_CREAT, 0644);

        if (!PFS_VALID_HANDLE_P(_handle)) {
            LOG(ERROR) << "FileCache::init: excl create `" << _fn << "' failed: " << strerror(errno);
            return false;
        }

        // 初始化前4字节的offset为4
        _read_offset = 4;
        unsigned char b[4];
        *(unsigned int *)b = _read_offset;
        // endian_itom_le(_read_offset, b);
        if (pfs_write(_handle, b, 4) != 4) {
            LOG(ERROR) << "FileCache::init: write `" << _fn << "' failed: " << strerror(errno);
            return false;
        }
    }

    // 计算有效数据长度
    calculate_valid_length();

    return true;
}

// 添加数据记录
bool FileCache::append(const void *ptr, unsigned int len) {
    if (!PFS_VALID_HANDLE_P(_handle)) return false;

    if (len == 0 || len > MAX_RECORD_LENGTH) {
        LOG(ERROR) << "FileCache::append: len size `" << len << "' invalid `" << _fn << "' failed: " << strerror(errno);
        return false;
    }

    // 将写指针指向文件尾部
    if (pfs_seek(_handle, 0, PSM_END) < 0) {
        LOG(ERROR) << "FileCache::append: seek `" << _fn << "' failed: " << strerror(errno);
        return false;
    }

    // 获取文件大小
    pfs_int64 size = pfs_get_file_size(_handle);
    if (size < 0) {
        LOG(ERROR) << "FileCache::append: get file size `" << _fn << "' failed: " << strerror(errno);
        return false;
    }

    unsigned char b[4];
    // endian_itom_le(len, b);
    *(unsigned int *)b = len;

    // 写入数据记录长度4字节，再写入数据块，最后再更新文件头4字节的偏移量
    if ((pfs_write(_handle, b, 4) != 4) || (pfs_write(_handle, ptr, len) != len)) {
        LOG(ERROR) << "FileCache::append: write `" << _fn << "' failed: " << strerror(errno);
        // 写入失败则truncate掉刚写入的数据
        if (pfs_set_file_size(_handle, size) == false) {
            LOG(ERROR) << "FileCache::append: set size `" << _fn << "' failed: " << strerror(errno);
        }
        return false;
    }

    // 计算有效数据长度
    calculate_valid_length();

    return true;
}

int FileCache::read_pkg() {
    if (!PFS_VALID_HANDLE_P(_handle)) return -1;

    pfs_int64 size = pfs_get_file_size(_handle);
    if (size < 0) {
        LOG(ERROR) << "FileCache::read_pkg: get file size `" << _fn << "' failed: " << strerror(errno);
        return -1;
    }
    // 检查是否读完文件
    if (_read_offset >= size) return 0;

    // 将读指针指向偏移量处
    unsigned char b[4];
    if (pfs_seek(_handle, (pfs_int64)_read_offset, PSM_BEGIN) < 0) {
        LOG(ERROR) << "FileCache::read_pkg: seek `" << _fn << ":" << _read_offset << "' failed: " << strerror(errno);
        return -1;
    }

    // 读取4个字节的数据长度记录
    if (pfs_read(_handle, b, 4) != 4) {
        LOG(ERROR) << "FileCache::read_pkg: read `" << _fn << "' pkg len failed: " << strerror(errno);
        return -1;
    }

    // unsigned int len = *(int *)b;
    unsigned int len = *(reinterpret_cast<int *>(b));

    if (len == 0 || len > size - _read_offset || len > MAX_RECORD_LENGTH) {
        LOG(ERROR) << "FileCache::read_pkg: `" << _fn << "' invalid pkg length: " << len;
        return -1;
    }

    _pkg.clear();
    // 清空buffer数据，确保buffer长度容纳得了len长度的数据
    if (!_pkg.ensure_size(len)) {
        LOG(ERROR) << "FileCache::read_pkg: alloc memory failed,fname:" << _fn.c_str();
        return -1;
    }

    char *buf = _pkg.get_buf_end();

    assert(buf);

    // 读取len长度的数据到buffer
    if (pfs_read(_handle, buf, len) != len) {
        LOG(ERROR) << "FileCache::read_pkg: read `" << _fn << "' " << len << " bytes failed: " << strerror(errno);
        return -1;
    }

    _pkg.buf_right += len;
    // _pkg.buf[_pkg.buf_right] = 0;

    return len;
}

// 将读取出错的文件进行备份
bool FileCache::backup_file() {
    if (!PFS_VALID_HANDLE_P(_handle)) return -1;

    std::string bak_name = _fn + "_bak";
    if (rename(_fn.c_str(), bak_name.c_str()) != 0) {
        LOG(ERROR) << "FileCache::backup_file: rename failed, fromname:`" << _fn << "', toname:`" << bak_name
                   << "', msg:" << strerror(errno);
        return false;
    }
    return true;
}

pfs_int64 FileCache::get_file_size() { return pfs_get_file_size(_handle); }

// 根据已读取的buffer的size，更新文件的offset
bool FileCache::drop_pkg() {
    if (!PFS_VALID_HANDLE_P(_handle)) return false;

    int len = _pkg.get_size();

    if (len > 0) {
        unsigned int off = _read_offset + len + 4;

        // updated @2020/04/27: 去掉，因为影响性能。
        // unsigned char b[4];
        // // endian_itom_le(off, b);
        // *(unsigned int *)b = off;
        // // 将写指针指向文件头
        // if (pfs_seek(_handle, 0, PSM_BEGIN) < 0) {
        //     LOG(ERROR) << "FileCache::drop_pkg: seek `" << _fn << "' failed: " << strerror(errno);
        //     return false;
        // }

        // // 写入重新计算后的offset
        // if (pfs_write(_handle, b, 4) != 4) {
        //     LOG(ERROR) << "FileCache::drop_pkg: write `" << _fn << "' offset failed: " << strerror(errno);
        //     return false;
        // }

        _read_offset = off;

        _pkg.clear();

        calculate_valid_length();
    }

    return true;
}
