// Author: LarryMeng, User

#include "read_write_detach_file_caches.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <butil/logging.h>

#include <limits>
#include <vector>
#include <fstream>
#include <iostream>

#include "slice.h"

const char* ReadWriteDetachFileCaches::kReadFilePtrDiskFilename = "read_fileptr.txt";
////////////////////////////////////////////////////////////////////////////////
ReadWriteDetachFileCaches::ReadWriteDetachFileCaches()
    : kDir("")
    , kPrefix("fe")
    , kMaxFileSize(50 * 1024 * 1024ULL)
    // , curr_read_fileno_(0)
    , curr_read_ptr_(ReadWriteDetachFileCaches::FilePtr(0, 0))
    , curr_write_fileno_(0)
    , curr_cache_size_(0)
    , b_write_memory_(false)
    , kReadFilePtrFullDiskFilename("")
    , kWriteMemoryThreshold(30 * 1024 * 1024ULL) {
    pthread_rwlock_init(&rwlock_, NULL);
}

ReadWriteDetachFileCaches::~ReadWriteDetachFileCaches() { pthread_rwlock_destroy(&rwlock_); }

bool ReadWriteDetachFileCaches::Init(const string& dir, const string& prefix, uint64_t max_file_size,
                                     uint64_t write_memory_threshold) {
    const_cast<string&>(kDir)                         = dir;
    const_cast<string&>(kPrefix)                      = prefix;
    const_cast<pfs_int64&>(kMaxFileSize)              = max_file_size;
    const_cast<string&>(kReadFilePtrFullDiskFilename) = string(kDir + "/") + string(kReadFilePtrDiskFilename);
    const_cast<pfs_int64&>(kWriteMemoryThreshold) =
        (0ULL == write_memory_threshold ? 30 * 1024 * 1024ULL : write_memory_threshold);

    // 初始化当前的读写文件号
    {
        CacheFileInit();

        char sz_cache_size[64];
        snprintf(sz_cache_size, sizeof(sz_cache_size), "%.2fMB(%lu)", curr_cache_size_ / (1024 * 1024 + 0.0),
                 curr_cache_size_.load());
        LOG(INFO) << "init_read_fileno=" << curr_read_ptr_.load().fileno
                  << " init_read_offset=" << curr_read_ptr_.load().offset << " init_write_fileno=" << curr_write_fileno_
                  << " init_cache_size=" << sz_cache_size;
    }

    // 初始化当前的读写文件句柄
    {
        curr_write_fp_ = OpenFile(curr_write_fileno_);
        curr_read_fp_  = OpenFile(curr_read_ptr_.load().fileno);
        curr_read_fp_->set_read_offset(curr_read_ptr_.load().offset);
    }

    return true;
}

bool ReadWriteDetachFileCaches::Append(const void* ptr, int len) {
    if (ptr == NULL || len <= 0) {
        LOG(ERROR) << "ReadWriteDetachFileCaches::Append failed, ptr is null or len less than 0";
        return false;
    }
    pthread_rwlock_wrlock(&rwlock_);

    bool ok = false;
    // append数据
    if (curr_write_fp_->append(ptr, len)) {
        ok = true;
        curr_cache_size_ += len;
    } else {
        LOG(ERROR) << "ReadWriteDetachFileCaches::Append: len size `" << len << "` failed: " << strerror(errno);
    }

    if (ok) {
        // filecache大于文件大小限制时, 再创建新的filecache.
        pfs_int64 fsize = curr_write_fp_->get_file_size();
        if (fsize >= kMaxFileSize) {
            curr_write_fileno_ += 1;
            curr_write_fp_ = OpenFile(curr_write_fileno_);
            LOG(INFO) << "curr_write_fileno=" << curr_write_fileno_;
        }
    }

    pthread_rwlock_unlock(&rwlock_);
    return ok;
}

int ReadWriteDetachFileCaches::BatchRead(vector<string>* p_vec, int batch_size) {
    int succ_read_num = 0;
    bool b_locked     = false;

    // 当前读的文件号
    uint64_t curr_read_fileno = curr_read_ptr_.load().fileno;

    // 当前批量读取的流程是:
    // 读取单条记录到缓冲区, 复制, 更新当前的读偏移, 然后继续读下一条.
    for (int idx = 0; idx < batch_size; ++idx) {
        if (curr_read_fileno == curr_write_fileno_) {
            // 读写是同一文件时才加读锁
            if (!b_locked) {
                pthread_rwlock_rdlock(&rwlock_);
                b_locked = true;
                fsync(curr_write_fp_->get_handle());
            }
            // added @2020/05/20: 当读快追上写时，写操作直接写内存缓存。
            pfs_int64 read_write_lag = curr_write_fp_->get_file_size() - curr_read_fp_->get_read_offset();
            read_write_lag           = read_write_lag < 0 ? 0 : read_write_lag;
            if (read_write_lag <= kWriteMemoryThreshold) {
                if (!b_write_memory_) {
                    b_write_memory_ = true;
                }
            } else if (b_write_memory_) {
                b_write_memory_ = false;
            }
        } else if (b_write_memory_) {
            b_write_memory_ = false;
        }

        string record;
        int iret = SingleRead(curr_read_fp_.get(), &record);
        if (0 < iret) {  // 成功读取
            p_vec->emplace_back(record);
            succ_read_num += 1;
            curr_cache_size_ -= iret;
            // 更新读文件指针
            curr_read_ptr_.store(FilePtr(curr_read_fileno, curr_read_fp_->get_read_offset()));
            continue;
        }

        // 读取失败或者完毕
        if (b_locked) {
            if (0 == iret) {
                curr_cache_size_ = 0;  // 既然读追上了写, 缓存的数量自然就是0了.
            }
            break;  // 不必读取了
        }

        // 读取异常则剔除文件并将文件备份
        if (0 > iret) {
            curr_read_fp_->backup_file();
            LOG(WARNING) << "read failed and backup: " << ConstructFullFileName(curr_read_fileno);
        }

        // 更新读文件号, 并打开下一文件用于读取.
        curr_read_fileno += 1;
        curr_read_fp_ = OpenFile(curr_read_fileno);
        LOG(INFO) << "curr_read_fileno=" << curr_read_fileno;
        // 更新读文件指针
        curr_read_ptr_.store(FilePtr(curr_read_fileno, curr_read_fp_->get_read_offset()));

        // // 删除读取完毕的文件
        // if (0 == iret) {
        //     string last_read_filename = ConstructFullFileName(curr_read_fileno_ - 1);
        //     ::unlink(last_read_filename.c_str());
        //     LOG(INFO) << "unlink last_read_filename: " << last_read_filename;
        // }
        // FileCache析构函数自动删除了
    }

    if (b_locked) {
        pthread_rwlock_unlock(&rwlock_);
    }
    return succ_read_num;
}
////////////////////////////////////////////////////////////////////////////////
static bool ConsumeDecimalNumber(logutil::Slice* in, uint64_t* val) {
    uint64_t v = 0;
    int digits = 0;
    while (!in->empty()) {
        char c = (*in)[0];
        if (c >= '0' && c <= '9') {
            ++digits;
            const unsigned int delta         = (c - '0');
            static const uint64_t kMaxUint64 = ~static_cast<uint64_t>(0);
            if (v > kMaxUint64 / 10 || (v == kMaxUint64 / 10 && delta > kMaxUint64 % 10)) {
                // Overflow
                return false;
            }
            v = (v * 10) + delta;
            in->remove_prefix(1);
        } else {
            break;
        }
    }
    *val = v;
    return (digits > 0);
}

// Owned filenames have the form: prefix.[0-9]+
static bool ParseFileName(const std::string& fname, uint64_t* number, const char* prefix) {
    logutil::Slice rest(fname);
    if (fname.length() > 1 && fname[0] == '/') {
        rest.remove_prefix(1);
    }

    const std::string kPrefixWithDot = std::string(prefix) + std::string(".");
    if (rest.starts_with(kPrefixWithDot)) {
        rest.remove_prefix(kPrefixWithDot.size());
        uint64_t num;
        if (!ConsumeDecimalNumber(&rest, &num)) {
            return false;
        }
        if (!rest.empty()) {
            return false;
        }
        *number = num;
        return true;
    }
    return false;
}

void ReadWriteDetachFileCaches::CacheFileInit() {
    // 获取缓存目录下的文件名
    std::vector<std::string> all_files;
    {
        ::DIR* dir = ::opendir(kDir.c_str());
        if (NULL == dir) {
            LOG(ERROR) << "opendir `" << kDir << "` failed: " << strerror(errno);
            return;
        }
        struct ::dirent* entry;
        while (NULL != (entry = ::readdir(dir))) {
            all_files.push_back(entry->d_name);
        }
        ::closedir(dir);
    }

    uint64_t min_fileno = std::numeric_limits<uint64_t>::max();
    uint64_t min_offset = 4;  // 文件写入时还是保留了头四个字节
    uint64_t max_fileno = 0;
    uint64_t cache_size = 0;
    bool b_existed_file = false;

    // 遍历每个文件
    for (const auto& iter : all_files) {
        uint64_t number;
        if (ParseFileName(iter, &number, kPrefix.c_str())) {
            b_existed_file = true;
            if (number < min_fileno) {
                min_fileno = number;
            }
            if (number > max_fileno) {
                max_fileno = number;
            }
        }
    }

    min_fileno = (std::numeric_limits<uint64_t>::max() == min_fileno ? 0 : min_fileno);

    // 从磁盘获取上次进程退出时保存的读文件指针信息
    FilePtr last_read_ptr;
    if (LoadReadFilePtr(&last_read_ptr)) {
        min_offset = last_read_ptr.offset;  // 读偏移
        if (min_fileno != last_read_ptr.fileno) {
            LOG(INFO) << "min_fileno(" << min_fileno << ") != last_read_fileno(" << last_read_ptr.fileno
                      << ")! max_fileno=" << max_fileno;
            // min_fileno 取值为 last_read_fileno 与 max_fileno 的最小值
            if (last_read_ptr.fileno < max_fileno) {
                min_fileno = last_read_ptr.fileno;
            } else {
                min_fileno = max_fileno;
                // 读偏移就是4
                min_offset = 4;
            }
            LOG(INFO) << "adjust min_fileno=" << min_fileno << " min_offset=" << min_offset;
        }
    }

    // 统计每个文件的缓存大小
    if (b_existed_file) {
        for (uint64_t fileno = min_fileno; fileno <= max_fileno; ++fileno) {
            FileCache fc(false);
            fc.init(Path(ConstructFullFileName(fileno).c_str()), 0);
            cache_size += fc.get_file_size();
            if (fileno == min_fileno) {
                cache_size -= min_offset;
            }
        }
    }

    // 最终的结果
    curr_read_ptr_.store(FilePtr(min_fileno, min_offset));
    curr_write_fileno_ = max_fileno;
    curr_cache_size_   = cache_size;
}

std::unique_ptr<FileCache> ReadWriteDetachFileCaches::OpenFile(uint64_t fileno) {
    std::unique_ptr<FileCache> fp = boost::make_unique<FileCache>(false);

    string full_name = ConstructFullFileName(fileno);
    if (0 == ::access(full_name.c_str(), F_OK)) {  // 文件已存在, 以写读模式打开(保留当前的数据和读偏移).
        fp->init(Path(full_name.c_str()), 0);
    } else {
        fp->init(Path(full_name.c_str()), 1);
    }

    return fp;
}

int ReadWriteDetachFileCaches::SingleRead(FileCache* fp, string* p_record) {
    // 根据当前的读偏移读取下一条数据, 并保存到缓冲区`_pkg`.
    int iret = fp->read_pkg();

    if (0 < iret) {
        // TODO(larry): 事先开辟一个缓冲区, 避免二次拷贝.
        p_record->assign((const char*)(fp->get_pkg_buf()), fp->get_pkg_size());
        // 更新文件的读偏移以及清除内部读缓冲区: 以便下次能正确读取下一条记录.
        fp->drop_pkg();
    }

    return iret;
}
////////////////////////////////////////////////////////////////////////////////
void ReadWriteDetachFileCaches::DumpReadFilePtr() {
    FilePtr ptr = curr_read_ptr_.load();

    std::ofstream os;
    os.open(kReadFilePtrFullDiskFilename);
    if (os.is_open()) {
        char buf[100];
        snprintf(buf, sizeof(buf), "%lu:%lu", ptr.fileno, ptr.offset);
        os << buf;
        os.close();
        // LOG(INFO) << "fileno=" << ptr.fileno << " offset=" << ptr.offset;
    } else {
        LOG(WARNING) << "failed to open: " << kReadFilePtrFullDiskFilename;
    }
}

bool ReadWriteDetachFileCaches::LoadReadFilePtr(FilePtr* p_ptr) {
    bool bret = false;
    std::ifstream in(kReadFilePtrFullDiskFilename);

    if (in.is_open()) {
        string line;
        if (getline(in, line)) {
            if (2 == sscanf(line.c_str(), "%lu:%lu", &(p_ptr->fileno), &(p_ptr->offset))) {
                bret = true;
                LOG(INFO) << "fileno=" << p_ptr->fileno << " offset=" << p_ptr->offset;
            }
        }
        in.close();
    } else {
        LOG(WARNING) << "failed to open: " << kReadFilePtrFullDiskFilename;
    }

    return bret;
}
