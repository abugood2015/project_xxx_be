// Author: Larry Meng

#include "set_manager.h"

namespace msg_retry {

const char *SetManager::kPendingSetFileName = "pending_set.txt";
const char *SetManager::kLastOffsetFileName = "last_offset.txt";
////////////////////////////////////////////////////////////////////////////////////////////////////
SetManager::SetManager(int cluster_id)
    : kClusterId(cluster_id), b_slaved_(false), buffer_last_read_offset_(0), kDir(""), pending_set_size_(0) {
    //
}

SetManager::~SetManager() { DumpSet(); }

void SetManager::Init(const std::string &dir, std::vector<uint64_t> *p_ptr_vec, bool b_slaved) {
    const_cast<std::string &>(kDir) = dir;

    b_slaved_ = b_slaved;
    LoadSet(p_ptr_vec);
}

void SetManager::InitData(const std::vector<uint64_t> &ptr_vec, logutil::WalManager *p_wal_manager) {
    p_wal_manager_ = p_wal_manager;

    for (const auto &ptr : ptr_vec) {
        // 数据项的智能指针
        std::shared_ptr<xxx::logutil::WalItem> p_item = std::make_shared<xxx::logutil::WalItem>();
        // 从失败WAL文件读取完整数据项
        bool bret = p_wal_manager_->GetOffsetItem(ptr, p_item.get());
        if (bret) {
            MarkFailedWithoutLock(p_item);
            auto result = pending_set_.insert(SetItem(p_item));
            if (result.second) {
                pending_set_size_ += 1;
            }
        } else {
            LOG(ERROR) << "GetOffsetItem failed! offset=" << ptr;
        }
    }
}

void SetManager::AddPending(std::shared_ptr<xxx::logutil::WalItem> item) {
    MarkPending(item);
    std::lock_guard<butil::Mutex> lock(pending_mutex_);
    auto result = pending_set_.insert(SetItem(item));
    if (result.second) {
        pending_set_size_ += 1;
    }
}

void SetManager::Delete(std::shared_ptr<xxx::logutil::WalItem> item) {
    std::lock_guard<butil::Mutex> lock(pending_mutex_);
    std::set<SetItem>::size_type n = pending_set_.erase(SetItem(item));
    if (1 == n) {
        pending_set_size_ -= 1;
    }
}

void SetManager::GetFailed(vector<std::shared_ptr<xxx::logutil::WalItem>> *p_vec) {
    std::lock_guard<butil::Mutex> lock(pending_mutex_);
    for (const auto &iter : pending_set_) {
        if (iter.item->status()) {  // 失败状态
            p_vec->push_back(iter.item);
            // 注意：必须恢复为待处理状态，避免被重传重试线程重复发送！
            MarkPending(iter.item);
        }
    }
}

uint64_t SetManager::GetMinOffset() {
    std::lock_guard<butil::Mutex> lock(pending_mutex_);
    // set有数据时取set的第一个元素
    if (pending_set_.size() > 0) {
        return pending_set_.begin()->item->ptr();
    }

    return 0;
}

bool SetManager::DumpSet() {
    uint64_t val = 0;
    {
        FILE *fp = fopen(logutil::MakeFileName(kDir, kLastOffsetFileName).c_str(), "w");
        if (!fp) {
            LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_ << " filename=" << kLastOffsetFileName
                       << " open for write failed: " << strerror(errno);
        } else {
            val         = buffer_last_read_offset_.load();
            int written = fprintf(fp, "%lu\n", val);
            if (written < 0) {
                LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                           << " write last_read_offset=" << val << " into file=" << kLastOffsetFileName
                           << " failed: " << strerror(errno);
            } else {
                LOG(INFO) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_ << " dump last_read_offset=" << val;
            }
            int fd = fileno(fp);
            if (-1 != fd) {
                if (-1 == fdatasync(fd)) {
                    LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                               << " filename=" << kLastOffsetFileName << " fdatasync failed: " << strerror(errno);
                }
            } else {
                LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                           << " filename=" << kLastOffsetFileName << " fileno failed: " << strerror(errno);
            }
            fclose(fp);
        }
    }

    std::set<SetItem> set;
    {
        std::lock_guard<butil::Mutex> lock(pending_mutex_);
        set = pending_set_;
    }

    // 注意：如果集合为空，那么此时就会生成一个空文件。
    // 不管集合是否为空都必须以w方式打开文件，否则有可能该文件一直保留有数据而此时集合为空！
    {
        FILE *fp = fopen(logutil::MakeFileName(kDir, kPendingSetFileName).c_str(), "w");
        if (!fp) {
            LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_ << " filename=" << kPendingSetFileName
                       << " open for write failed: " << strerror(errno);
        } else {
            for (const auto &iter : set) {
                int written = fprintf(fp, "%lu\n", iter.item->ptr());
                if (written < 0) {
                    LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                               << " write set-ptr=" << iter.item->ptr() << " into file=" << kPendingSetFileName
                               << " failed: " << strerror(errno);
                }
            }
            int fd = fileno(fp);
            if (-1 != fd) {
                if (-1 == fdatasync(fd)) {
                    LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                               << " filename=" << kPendingSetFileName << " fdatasync failed: " << strerror(errno);
                }
            } else {
                LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                           << " filename=" << kPendingSetFileName << " fileno failed: " << strerror(errno);
            }
            fclose(fp);
        }
    }

    // 日志
    LOG(INFO) << "cluster-" << kClusterId << " slaved=" << b_slaved_ << " dump: set-size=" << set.size()
              << " last-offset=" << val;

    return true;
}

void SetManager::LoadSet(std::vector<uint64_t> *p_ptr_vec) {
    // 待处理集合offset文件
    {
        FILE *fp = fopen(logutil::MakeFileName(kDir, kPendingSetFileName).c_str(), "r");
        if (!fp) {
            LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                       << " failed to open pending_set=" << kPendingSetFileName << " for read: " << strerror(errno);
        } else {
            char sz_buf[100];
            while (NULL != fgets(sz_buf, sizeof(sz_buf), fp)) {
                if (sz_buf[strlen(sz_buf) - 1] == '\n') {
                    sz_buf[strlen(sz_buf) - 1] = '\0';
                }
                uint64_t ptr = strtoull(sz_buf, NULL, 10);
                p_ptr_vec->push_back(ptr);
            }
            fclose(fp);
        }
    }

    {
        FILE *fp = fopen(logutil::MakeFileName(kDir, kLastOffsetFileName).c_str(), "r");
        if (!fp) {
            LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                       << " failed to open last_offset=" << kLastOffsetFileName << " for read: " << strerror(errno);
        } else {
            char sz_buf[100];
            if (NULL != fgets(sz_buf, sizeof(sz_buf), fp)) {
                if (sz_buf[strlen(sz_buf) - 1] == '\n') {
                    sz_buf[strlen(sz_buf) - 1] = '\0';
                }
                buffer_last_read_offset_ = strtoull(sz_buf, NULL, 10);
            } else {
                LOG(ERROR) << "cluster_id=" << kClusterId << " slaved=" << b_slaved_
                           << " failed to read last_read_offset from: " << kLastOffsetFileName;
            }
            fclose(fp);
        }
    }

    // 日志
    std::stringstream ss;
    ss << "cluster-" << kClusterId << " slaved=" << b_slaved_ << " load: set-size=" << p_ptr_vec->size()
       << " last-offset=" << buffer_last_read_offset_;
    LOG(INFO) << ss.str();
    {
        time_t now = time(NULL);
        struct tm time_struct;
        struct tm *pt = localtime_r(&now, &time_struct);
        printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
               pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, ss.str().c_str());
        fflush(stdout);
    }
}

}  // namespace msg_retry
