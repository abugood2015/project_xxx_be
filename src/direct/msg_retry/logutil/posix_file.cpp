// Author: Larry Meng

#include "logutil/posix_file.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>  // for min
#include <cstdio>
#include <cstring>

namespace logutil {

namespace {
Status PosixError(const std::string& context, int error_number) {
    if (error_number == ENOENT) {
        return Status::NotFound(context, std::strerror(error_number));
    } else {
        return Status::IOError(context, std::strerror(error_number));
    }
}
}  // namespace

Status PosixFile::AppendOpen(const std::string& filename, int* p_fd) {
    // // *p_fd = ::open(filename.c_str(), O_APPEND | O_WRONLY | O_CREAT, 0644);
    // // 改成可读写的模式
    // *p_fd = ::open(filename.c_str(), O_APPEND | O_RDWR | O_CREAT, 0644);
    // 去掉APPEND
    *p_fd = ::open(filename.c_str(), O_RDWR | O_CREAT, 0644);
    if (*p_fd < 0) {
        return PosixError(filename, errno);
    }
    // 然后移动指定到文件末尾
    {
        // The file offset is set to offset bytes.
        if (::lseek(*p_fd, GetFileSize(filename), SEEK_SET) ==
            static_cast<off_t>(-1)) {
            return PosixError(filename, errno);
        }
    }
    return Status::OK();
}

Status PosixFile::TruncOpen(const std::string& filename, int* p_fd) {
    // *p_fd = ::open(filename.c_str(), O_TRUNC | O_WRONLY | O_CREAT, 0644);
    // 改成可读写的模式
    *p_fd = ::open(filename.c_str(), O_TRUNC | O_RDWR | O_CREAT, 0644);
    if (*p_fd < 0) {
        return PosixError(filename, errno);
    }
    return Status::OK();
}

Status PosixFile::ReadOpen(const std::string& filename, int* p_fd) {
    *p_fd = ::open(filename.c_str(), O_RDONLY);
    if (*p_fd < 0) {
        return PosixError(filename, errno);
    }
    return Status::OK();
}

bool PosixFile::FileExists(const std::string& filename) {
    return ::access(filename.c_str(), F_OK) == 0;
}

Status PosixFile::GetChildren(const std::string& directory_path,
                              std::vector<std::string>* result) {
    result->clear();
    ::DIR* dir = ::opendir(directory_path.c_str());
    if (dir == NULL) {
        return PosixError(directory_path, errno);
    }
    struct ::dirent* entry;
    while ((entry = ::readdir(dir)) != NULL) {
        // result->emplace_back(entry->d_name);
        result->push_back(entry->d_name);
    }
    ::closedir(dir);
    return Status::OK();
}

Status PosixFile::DeleteFile(const std::string& filename) {
    if (::unlink(filename.c_str()) != 0) {
        return PosixError(filename, errno);
    }
    return Status::OK();
}

bool PosixFile::DirExists(const std::string& directory_path) {
    ::DIR* dir = ::opendir(directory_path.c_str());
    if (NULL == dir) {
        return false;
    }
    ::closedir(dir);
    return true;
}

Status PosixFile::CreateDir(const std::string& dirname) {
    if (::mkdir(dirname.c_str(), 0755) != 0) {
        return PosixError(dirname, errno);
    }
    return Status::OK();
}

Status PosixFile::DeleteDir(const std::string& dirname) {
    if (::rmdir(dirname.c_str()) != 0) {
        return PosixError(dirname, errno);
    }
    return Status::OK();
}

uint64_t PosixFile::GetFileSize(const std::string& filename) {
    struct ::stat file_stat;
    if (::stat(filename.c_str(), &file_stat) != 0) {
        return 0;
    }
    return file_stat.st_size;
}

Status PosixFile::RenameFile(const std::string& src,
                             const std::string& target) {
    if (std::rename(src.c_str(), target.c_str()) != 0) {
        return PosixError(src, errno);
    }
    return Status::OK();
}
////////////////////////////////////////////////////////////////////////////////
PosixFile::PosixFile(std::string filename, int fd)
    : filename_(filename), fd_(fd), pos_(0) {}

PosixFile::~PosixFile() {
    if (fd_ >= 0) {
        // Ignoring any potential errors
        Close();
    }
}

Status PosixFile::Append(const Slice& data) {
    // const char* src = data.data();
    // size_t left     = data.size();
    // while (left != 0) {
    //     ssize_t done = ::write(fd_, src, left);
    //     if (done < 0) {
    //         if (errno == EINTR) {
    //             continue;  // Retry
    //         }
    //         return PosixError(filename_, errno);
    //     }
    //     left -= done;
    //     src += done;
    // }
    // return Status::OK();
    size_t write_size      = data.size();
    const char* write_data = data.data();

    // Fit as much as possible into buffer.
    size_t copy_size = std::min(write_size, kWritableFileBufferSize - pos_);
    std::memcpy(buf_ + pos_, write_data, copy_size);
    write_data += copy_size;
    write_size -= copy_size;
    pos_ += copy_size;
    if (write_size == 0) {
        return Status::OK();
    }

    // Can't fit in buffer, so need to do at least one write.
    Status status = FlushBuffer();
    if (!status.ok()) {
        return status;
    }

    // Small writes go to buffer, large writes are written directly.
    if (write_size < kWritableFileBufferSize) {
        std::memcpy(buf_, write_data, write_size);
        pos_ = write_size;
        return Status::OK();
    }
    return WriteUnbuffered(write_data, write_size);
}

Status PosixFile::Flush() { return FlushBuffer(); }

Status PosixFile::Sync() {
    // 先刷应用层的缓存
    Status status = FlushBuffer();
    if (!status.ok()) {
        return status;
    }

    // 再同步
    // Ensures that all the caches associated with the given file descriptor's
    // data are flushed all the way to durable media, and can withstand power
    // failures.
    bool sync_success = ::fsync(fd_) == 0;
    if (sync_success) {
        return Status::OK();
    }
    return PosixError(filename_, errno);
}

Status PosixFile::SequentialRead(size_t n, Slice* result, char* scratch) {
    Status status;
    while (true) {
        ::ssize_t read_size = ::read(fd_, scratch, n);
        // On error, -1 is returned, and errno is set appropriately.
        if (read_size < 0) {  // Read error.
            if (errno == EINTR) {
                continue;  // Retry
            }
            status = PosixError(filename_, errno);
            break;
        }
        *result = Slice(scratch, read_size);
        break;
    }
    return status;
}

Status PosixFile::Skip(uint64_t n) {
    // The file offset is set to its current location plus offset bytes.
    if (::lseek(fd_, n, SEEK_CUR) == static_cast<off_t>(-1)) {
        return PosixError(filename_, errno);
    }
    return Status::OK();
}
Status PosixFile::SkipFirst(uint64_t n) {
    // The file offset is set to offset bytes.
    if (::lseek(fd_, n, SEEK_SET) == static_cast<off_t>(-1)) {
        return PosixError(filename_, errno);
    }
    return Status::OK();
}

Status PosixFile::Close() {
    // Status status;
    // if (::close(fd_) < 0) {
    //     status = PosixError(filename_, errno);
    // }
    // fd_ = -1;
    // return status;
    Status status          = FlushBuffer();
    const int close_result = ::close(fd_);
    if (close_result < 0 && status.ok()) {
        status = PosixError(filename_, errno);
    }
    fd_ = -1;
    return status;
}
////////////////////////////////////////////////////////////////////////////////
Status PosixFile::FlushBuffer() {
    Status status = WriteUnbuffered(buf_, pos_);
    pos_          = 0;
    return status;
}

Status PosixFile::WriteUnbuffered(const char* data, size_t size) {
    while (size > 0) {
        ssize_t write_result = ::write(fd_, data, size);
        if (write_result < 0) {
            if (errno == EINTR) {
                continue;  // Retry
            }
            return PosixError(filename_, errno);
        }
        data += write_result;
        size -= write_result;
    }
    return Status::OK();
}

}  // namespace logutil
