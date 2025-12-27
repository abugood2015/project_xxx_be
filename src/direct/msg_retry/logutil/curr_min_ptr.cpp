// Author: Larry Meng

#include "logutil/curr_min_ptr.h"

namespace logutil {

const char *CurrMinPtr::kFileName       = "min_ptr.txt";
const char *CurrMinPtr::kBackupFileName = "min_ptr_backup.txt";
////////////////////////////////////////////////////////////////////////////////
CurrMinPtr::CurrMinPtr() : dir_(""), curr_min_ptr_(0), log_cb_(NULL) {}

CurrMinPtr::~CurrMinPtr() {}

void CurrMinPtr::Init(const std::string &dir, const LogCallback &cb) {
    dir_    = dir;
    log_cb_ = cb;

    // 目录不存在则创建
    if (!PosixFile::DirExists(dir_)) {
        PosixFile::CreateDir(dir_);
    }

    // 从文件读取min_curr_ptr的值
    uint64_t ptr = 0;
    Status s     = Read(MakeFileName(dir_, kFileName), &ptr);
    if (!s.ok() || 0UL == ptr) {
        Read(MakeFileName(dir_, kBackupFileName), &ptr);
    }
    {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf),
                 "CurrMinPtr Init curr_min_ptr: %lu(%u:%u)", ptr,
                 FromPtr(ptr).fileno, FromPtr(ptr).offset);
        LOGUTIL_INFO(log_buf);
    }
    curr_min_ptr_.store(ptr);
}

Status CurrMinPtr::Save(uint64_t min_ptr) {
    curr_min_ptr_.store(min_ptr);

    std::string filename        = MakeFileName(dir_, kFileName);
    std::string backup_filename = MakeFileName(dir_, kBackupFileName);
    // 重命名
    ::rename(filename.c_str(), backup_filename.c_str());

    int fd;
    Status s = PosixFile::TruncOpen(filename, &fd);
    if (!s.ok()) {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf),
                 "CurrMinPtr_Save open %s for write failed: %s",
                 filename.c_str(), s.ToString().c_str());
        LOGUTIL_WARN(log_buf);
        return s;
    }
    PosixFile dest(filename, fd);
    char sz_buf[kBufSize];
    snprintf(sz_buf, sizeof(sz_buf), "%lu", min_ptr);
    dest.Append(Slice(sz_buf));
    dest.Close();

    // 日志
    {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf),
                 "CurrMinPtr_Save min_curr_ptr=%lu in %s", min_ptr,
                 filename.c_str());
        LOGUTIL_DEBUG(log_buf);
    }

    return Status::OK();
}
////////////////////////////////////////////////////////////////////////////////
Status CurrMinPtr::Read(const std::string filename, uint64_t *p_ptr) {
    int fd;
    Status s = PosixFile::ReadOpen(filename, &fd);
    if (!s.ok()) {
        return s;
    }
    PosixFile dest(filename, fd);

    char sz_buf[kBufSize];
    Slice slice;
    s = dest.SequentialRead(kBufSize, &slice, sz_buf);
    if (!s.ok()) {
        return s;
    }
    dest.Close();

    *p_ptr = strtoull(sz_buf, NULL, 10);
    return Status::OK();
}

}  // namespace logutil
