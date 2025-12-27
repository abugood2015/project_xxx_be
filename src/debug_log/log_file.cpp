// Author: Meng
#include "log_file.h"

namespace debug_log {

////////////////////////////////////////////////////////////////////////////////
int LogFile::Close() {
    if (-1 == fd_) {
        return 0;
    }
    // 刷新应用层的缓存到文件.
    Flush();

    int iret = 0;
    if (fd_ >= 0) {
        const int close_result = ::close(fd_);
        if (0 != close_result) {
            LOG(WARNING) << "close " << full_filename_ << " failed: " << std::strerror(errno);
            iret = -1;
        }
    }
    fd_ = -1;
    LOG(INFO) << "LogFile::Close " << full_filename_;

    return iret;
}

int LogFile::Write(DebugItem* p_item) {
    // 更新时间戳
    last_write_ts_ = butil::gettimeofday_ms();

    // 先加入缓存
    buffer_.push_back(CacheItem(p_item));
    buffer_size_ += p_item->len;

    // 如果行数或者大小超过阈值, 则刷新到磁盘.
    if (buffer_.size() >= kWritableFileBufferLine || buffer_size_ >= kWritableFileBufferSize) {
        Flush();
    }
    return 0;
}

int LogFile::Flush() {
    // 更新时间戳
    last_flush_ts_ = butil::gettimeofday_ms();

    // 以下操作：将最新的日志信息排在文件的前面。

    //////////////////////////////////////////////////////////////////
    // 步骤一：移动文件指针到文件开头
    //////////////////////////////////////////////////////////////////
    ::lseek(fd_, fixed_header_.size(), SEEK_SET);

    //////////////////////////////////////////////////////////////////
    // 步骤二：拷贝当前文件内容
    //////////////////////////////////////////////////////////////////
    size_t copy_size = FileSize() - fixed_header_.size();
    if (copy_size > MySingleton<global::Global>::instance().DebugEnvLogFileTruncateThreshold()) {
        copy_size = MySingleton<global::Global>::instance().DebugEnvLogFileTruncateThreshold();
    }
    // 读取
    if (copy_size > 0) {
        while (true) {
            ::ssize_t read_size = ::read(fd_, p_reserved_buf_, copy_size);
            // On error, -1 is returned, and errno is set appropriately.
            if (read_size < 0) {  // Read error.
                if (errno == EINTR) {
                    continue;  // Retry
                }
                LOG(WARNING) << "read " << full_filename_ << " failed: " << std::strerror(errno);
                copy_size = 0;
            } else {
                copy_size = read_size;
            }
            break;
        }
    }

    //////////////////////////////////////////////////////////////////
    // 步骤三：倒序遍历vector写入临时缓冲区
    //////////////////////////////////////////////////////////////////
    // 记得重新定位!!!
    ::lseek(fd_, fixed_header_.size(), SEEK_SET);
    for (auto rit = buffer_.rbegin(); buffer_.rend() != rit; ++rit) {
        WriteToBuffer(FormatLog(rit));
        // 在这里对DebugItem指针进行释放
        delete (rit->p_item);
        rit->p_item = NULL;
    }

    //////////////////////////////////////////////////////////////////
    // 步骤四：将临时缓冲区刷入磁盘
    //////////////////////////////////////////////////////////////////
    FlushBuffer();

    buffer_.clear();
    buffer_size_ = 0;

    //////////////////////////////////////////////////////////////////
    // 步骤五：将步骤二拷贝的数据也刷入磁盘
    //////////////////////////////////////////////////////////////////
    if (copy_size > 0) {
        WriteUnbuffered(reinterpret_cast<char*>(p_reserved_buf_), copy_size);
    }

    return 0;
}

int LogFile::Truncate() {
    // 先刷盘
    Flush();

    // 避免出现空洞
    size_t reserved_size     = MySingleton<global::Global>::instance().DebugEnvLogFileMaxSize();
    uint64_t before_filesize = FileSize();
    if (reserved_size >= before_filesize) {
        return 0;
    }

    // 因为最新的日志在前面, 所以直接截断就可以了.
    int iret = ::ftruncate(fd_, reserved_size);
    if (0 != iret) {
        LOG(WARNING) << "ftruncate " << full_filename_ << " failed: " << std::strerror(errno);
        return -1;
    }

    LOG(INFO) << "Truncate " << full_filename_ << ": " << before_filesize << " => " << FileSize();

    return 0;
}
////////////////////////////////////////////////////////////////////////////////
int LogFile::Open() {
    // 在打开/创建文件之前, 先判断文件是否存在.
    bool b_file_existed = (0 == ::access(full_filename_.c_str(), F_OK));

    // 去掉APPEND, 使得lseek起作用.
    fd_ = ::open(full_filename_.c_str(), O_RDWR | O_CREAT, 0644);
    if (fd_ < 0) {
        LOG(WARNING) << "open " << full_filename_ << " failed: " << std::strerror(errno);
        return -1;
    }
    LOG(INFO) << "LogFile::Open " << full_filename_;

    // 确定固定的头部字符串
    {
        bool b_existed;
        string app_name = ::xxx::Singleton<AppidNameMapping>::get()->GetAppName(app_id_, &b_existed);
        if (!b_existed) {
            app_name = "unknown_app";
        }
        string logo_text = R"(________  ________  ___  ________   ________     
|\   __  \|\   __  \|\  \|\   ___  \|\   __  \    
\ \  \|\ /\ \  \|\  \ \  \ \  \\ \  \ \  \|\  \   
 \ \   __  \ \   __  \ \  \ \  \\ \  \ \   __  \  
  \ \  \|\  \ \  \ \  \ \  \ \  \\ \  \ \  \ \  \ 
   \ \_______\ \__\ \__\ \__\ \__\\ \__\ \__\ \__\
    \|_______|\|__|\|__|\|__|\|__| \|__|\|__|\|__|
)";
        fixed_header_ =
            fmt::format("{}\n>>>>>>>>> app={} uri={} event={} <<<<<<<<<\n\n", logo_text, app_name, uri_, event_name_);
    }
    // 文件之前尚未存在: 写入固定的头部字符串!
    if (!b_file_existed) {
        WriteUnbuffered(fixed_header_.data(), fixed_header_.size());
    } else {  // 文件已存在
        ::lseek(fd_, 0, SEEK_END);
    }

    return 0;
}

int LogFile::WriteToBuffer(const string& data) {
    size_t write_size      = data.size();
    const char* write_data = data.data();

    // Fit as much as possible into buffer.
    size_t copy_size = std::min(write_size, kWritableFileBufferSize - tmp_pos_);
    std::memcpy(tmp_buf_ + tmp_pos_, write_data, copy_size);
    write_data += copy_size;
    write_size -= copy_size;
    tmp_pos_ += copy_size;
    if (write_size == 0) {
        return 0;
    }

    // Can't fit in buffer, so need to do at least one write.
    FlushBuffer();

    // Small writes go to buffer, large writes are written directly.
    if (write_size < kWritableFileBufferSize) {
        std::memcpy(tmp_buf_, write_data, write_size);
        tmp_pos_ = write_size;
        return 0;
    }
    return WriteUnbuffered(write_data, write_size);
}

void LogFile::FlushBuffer() {
    WriteUnbuffered(tmp_buf_, tmp_pos_);
    tmp_pos_ = 0;
}

int LogFile::WriteUnbuffered(const char* data, size_t size) {
    while (size > 0) {
        ssize_t write_result = ::write(fd_, data, size);
        if (write_result < 0) {
            if (errno == EINTR) {
                continue;  // Retry
            }
            LOG(WARNING) << "write " << full_filename_ << " failed: " << std::strerror(errno);
            return -1;
        }
        data += write_result;
        size -= write_result;
    }

    return 0;
}
////////////////////////////////////////////////////////////////////////////////
string LogFile::FormatLog(const vector<CacheItem>::reverse_iterator& iter) {
    std::string s = fmt::format("{}\n", timestamptodate(iter->ts));

    // 解析成功的请求日志
    if (iter->p_item->b_status) {
        s += fmt::format("topic  = {}\n", iter->p_item->topic);
        s += fmt::format("app_id = {}\n", iter->p_item->app_id);
        s += fmt::format("data   = {}\n", iter->p_item->info);
    } else {
        s += fmt::format("{}\n", iter->p_item->info);
    }

    s += "\n";
    return s;
}

}  // namespace debug_log
