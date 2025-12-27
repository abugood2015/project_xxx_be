// Author: Larry Meng

#include "logutil/wal_manager.h"
#include <fcntl.h>
#include <butil/logging.h>

namespace logutil {

const char* WalManager::kFileNamePrefix = "wal";
int WalManager::kSleepMsBeforeSync      = 500;
////////////////////////////////////////////////////////////////////////////////
WalManager::WalManager(bool is_write, int id)
    : wal_dir_("")
    , min_fileno_(0)
    , dest_(NULL)
    , writer_(NULL)
    , batch_writer_(NULL)
    , normal_source_(NULL)
    , retry_source_(NULL)
    , normal_reader_(NULL)
    , retry_reader_(NULL)
    , log_cb_(NULL)
    , sync_file_(NULL)
    , b_write_(is_write)
    , kId(id) {}

WalManager::~WalManager() {
    // 重置
    Reset();

    LOG(INFO) << "WalManager-" << kId << " exit.";
}

void WalManager::Init(const std::string& dir, uint64_t read_ptr, const LogCallback& cb, SyncFile* p_sync_file,
                      uint32_t* p_max_fileno) {
    // 重置
    Reset();

    wal_dir_   = dir;
    log_cb_    = cb;
    sync_file_ = p_sync_file;

    // read_ptr_取自本集群保存的last_read_offset,不存在时为0, 从最小文件开始读
    normal_read_ptr_.store(FromPtr(read_ptr));
    retry_read_ptr_.store(FromPtr(read_ptr));
    written_ptr_.store(FilePtr(0, 0));

    // 目录不存在则创建
    if (!PosixFile::DirExists(wal_dir_)) {
        PosixFile::CreateDir(wal_dir_);
    }

    // 获取目录下的wal文件列表(升序)
    // 注意: 得到的文件名是包含路径的!!!
    VectorLog log_vec;
    Status s = GetSortedFile(wal_dir_, kFileNamePrefix, &log_vec, p_max_fileno);
    if (!s.ok()) {
        LOG(WARNING) << "WalManager-" << kId << " GetSortedFile from " << wal_dir_ << " failed: " << s.ToString();
    }
    if (!(log_vec.empty())) {
        min_fileno_.store(log_vec.front().FileNo());
        // 最大的文件号与当前偏移
        written_ptr_.store(
            FilePtr(log_vec.back().FileNo(), static_cast<uint32_t>(PosixFile::GetFileSize(log_vec.back().FileName()))));
    }

    // 确保读偏移不会超过写偏移
    if (ToPtr(normal_read_ptr_.load()) > ToPtr(written_ptr_.load())) {
        LOG(INFO) << "WalManager-" << kId << " adjust read_ptr " << normal_read_ptr_.load().fileno << ":"
                  << normal_read_ptr_.load().offset << " -> " << written_ptr_.load().fileno << ":"
                  << written_ptr_.load().offset << "(written_ptr)";
        normal_read_ptr_.store(written_ptr_.load());
    }
    // 确保读偏移存在
    if (ToPtr(normal_read_ptr_.load()) < ToPtr(min_fileno_.load(), 0)) {
        LOG(INFO) << "WalManager-" << kId << " adjust read_ptr " << normal_read_ptr_.load().fileno << ":"
                  << normal_read_ptr_.load().offset << " -> " << min_fileno_.load() << ":0(min_fileno)";
        normal_read_ptr_.store(FilePtr(min_fileno_.load(), 0));
    }

    // 负责写的wal manager
    if (b_write_) {
        OpenForWrite(false /* trunc */);

        // 批量写入器
        batch_writer_ = new BatchWriter(
            written_ptr_.load().fileno, dest_, writer_,
            std::bind(&WalManager::WriteCB, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3),
            std::bind(&WalManager::BatchWriteCB, this, std::placeholders::_1, std::placeholders::_2),
            std::bind(&WalManager::FileFinishedCB, this, std::placeholders::_1, std::placeholders::_2,
                      std::placeholders::_3),
            kMaxFileSize);
    }
}

Status WalManager::AddItem(const xxx::logutil::WalItem& item) {
    // 当前打开的文件失败
    if (NULL == dest_ || NULL == writer_) {
        {
            // 离开作用域时会自动解锁halfway_mutex_
            boost::mutex::scoped_lock l(halfway_mutex_);
            if (NULL == dest_ || NULL == writer_) {  // double check
                OpenForWrite(false /* trunc */);     // 尝试追加打开
                batch_writer_->set_writer(dest_, writer_);
            }
        }
        if (NULL == dest_ || NULL == writer_) {
            LOG(WARNING) << "WalManager_AddPtr failed because dest_ or writer_ is NULL!";
            return Status::IOError("");
        }
    }

    // 将消息写入当前文件
    Status s;
    {
        std::string msg;
        item.SerializeToString(&msg);
        uint32_t fileno;
        uint32_t offset;
        s = batch_writer_->Write(Slice(msg), &fileno, &offset);
    }

    return s;
}

FilePtr WalManager::LastWrittenFp() { return written_ptr_.load(); }

bool WalManager::Next(xxx::logutil::WalItem* p_item) {
    // 文件打开失败的处理
    while ((NULL == normal_source_ || NULL == normal_reader_)) {
        FilePtr now_read_fp    = normal_read_ptr_.load();
        FilePtr now_written_fp = written_ptr_.load();
        if (ToPtr(now_read_fp) >= ToPtr(now_written_fp)) {
            break;
        }
        if (OpenForRead(false)) {
            break;
        }
        // 下个文件
        normal_read_ptr_.store(FilePtr(now_read_fp.fileno + 1, 0));
    }
    if (NULL == normal_source_ || NULL == normal_reader_) {
        // 下次再尝试读取吧
        return false;
    }

    while (true) {
        FilePtr now_read_fp    = normal_read_ptr_.load();
        FilePtr now_written_fp = written_ptr_.load();
        // 读写不是同一文件
        if (now_read_fp.fileno < now_written_fp.fileno) {
            std::string scratch;
            bool bret = ReadImpl(p_item, &scratch, now_read_fp.fileno, false);
            if (!bret) {  // EOF
                // 下个文件
                normal_read_ptr_.store(FilePtr(now_read_fp.fileno + 1, 0));
                // 记得打开
                if (!OpenForRead(false)) {
                    return false;  // 下次再尝试读取吧
                }
                continue;
            }
            ReadSucc(now_read_fp.fileno);
            return true;
        } else {  // 读写同一文件
            // 读不能超过写
            if (now_read_fp.offset >= now_written_fp.offset) {
                return false;
            }
            // added @2019/06/29 by Larry:
            // 读写的差距小于一个Block就要通知同步线程了.
            if (now_written_fp.offset < now_read_fp.offset + kBlockSize) {
                sync_file_->update_offset(now_read_fp.offset, now_written_fp.offset);
            }
            std::string scratch;
            bool bret = ReadImpl(p_item, &scratch, now_read_fp.fileno, false);
            if (!bret) {  // EOF
                // 出现这种情况的绝大部分原因是: 读跟上写了,
                // 读到的不是一个完整记录, 一直读到EOF.

                // 休眠, 避免磁盘IO过高.
                std::this_thread::sleep_for(std::chrono::milliseconds(kSleepMsBeforeSync));
                // 同步到磁盘
                sync_file_range(curr_written_fd_, now_read_fp.offset, 0,
                                SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER);
                // 重置
                normal_reader_->Reset(now_read_fp.offset);

                // 再继续读!
                bret = ReadImpl(p_item, &scratch, now_read_fp.fileno, false);
                if (!bret) {  // EOF
                    LOG(WARNING) << "WalManager-" << kId << " ReadImpl failed! rd=" << now_read_fp.fileno << ":"
                                 << now_read_fp.offset << " wr=" << now_written_fp.fileno << ":"
                                 << now_written_fp.offset;

                    // @2019/06/29 fixed by User and larry:
                    // 要删除啊, 否则导致内存泄漏.
                    if (NULL != normal_reader_) {
                        delete normal_reader_;
                    }
                    normal_reader_ = NULL;
                    // 有可能停止写入了, 但是不能无限循环的读!
                    normal_read_ptr_.store(FilePtr(now_written_fp.fileno, now_written_fp.offset));
                    // 下次再尝试读取吧
                    return false;
                }

                // // 恢复offset
                // // Status s = source_->SkipFirst(now_read_fp.offset);
                // // if (!s.ok()) {
                // //     char log_buf[kMaxLogSize];
                // //     snprintf(log_buf, sizeof(log_buf),
                // //              "WalManager_Read SkipFirst failed: %s",
                // //              s.ToString().c_str());
                // //     LOGUTIL_WARN(log_buf);
                // //     return false;
                // // }
                // // 注意: 因为设置了offset(传参),
                // // 此时BlockReader内部已经对source_进行lseek处理了!
                // reader_ = new BlockReader(
                //     source_, NULL /*Reporter*/, true /*checksum*/,
                //     now_read_fp.offset /*initial_offset*/);
            }  // ReadImpl
            ReadSucc(now_read_fp.fileno);
            return true;
        }  // 读写同一文件
    }      // while
}

bool WalManager::GetOffsetItem(uint64_t offset, xxx::logutil::WalItem* p_item) {
    FilePtr fp = FromPtr(offset);
    if (fp.fileno < min_fileno_.load() || fp.fileno > written_ptr_.load().fileno) {
        LOG(INFO) << "Offset read failed, read offset " << fp.fileno << ":" << fp.offset
                  << " is less than min_fileno_:" << min_fileno_.load();
        return false;
    }

    // 重发线程已打开文件且是offset所在的文件
    if (retry_source_ != NULL && retry_reader_ != NULL && fp.fileno == retry_read_ptr_.load().fileno) {
        retry_reader_->Reset(fp.offset);

        std::string scratch;
        if (!ReadImpl(p_item, &scratch, fp.fileno, true)) {
            LOG(INFO) << "Offset read failed, read offset " << fp.fileno << ":" << fp.offset;

            // 重新打开文件读
            retry_read_ptr_.store(fp);
            if (!OpenForRead(true)) {
                LOG(INFO) << "Offset open read failed, retry_read_ptr " << fp.fileno << ":" << fp.offset;
                return false;
            }

            if (!ReadImpl(p_item, &scratch, fp.fileno, true)) {
                LOG(INFO) << "Offset open read failed, read offset " << fp.fileno << ":" << fp.offset;
                return false;
            } else {
                return true;
            }
        } else {
            return true;
        }
    } else {
        // 重新打开offset所在文件读
        retry_read_ptr_.store(fp);
        if (!OpenForRead(true)) {
            LOG(INFO) << "Offset open read failed, retry_read_ptr " << fp.fileno << ":" << fp.offset;
            return false;
        }

        std::string scratch;
        if (!ReadImpl(p_item, &scratch, fp.fileno, true)) {
            LOG(INFO) << "Offset open read failed, read offset " << fp.fileno << ":" << fp.offset;
            return false;
        } else {
            return true;
        }
    }

    return false;
}

void WalManager::CheckPoint(uint64_t curr_min_ptr) {
    // 由写wal的WalManager负责删除, 单线程操作
    if (!b_write_) {
        return;
    }

    uint32_t check_fileno = FromPtr(curr_min_ptr).fileno;

    if (check_fileno <= min_fileno_.load()) {
        LOG(INFO) << "WalManager-" << kId << "-CheckPoint: check_fileno(" << check_fileno << ") <= min_fileno("
                  << min_fileno_.load() << ") Do nothing. curr_min_ptr=" << curr_min_ptr;
        return;
    }
    // 删除checkpoint之前的文件
    for (; min_fileno_.load() < check_fileno; min_fileno_++) {
        std::string filename = MakeFileName(wal_dir_, kFileNamePrefix, min_fileno_);
        PosixFile::DeleteFile(filename);
        for (const auto p_wal_manager : read_wal_manager_array) {
            p_wal_manager->UpdateMinFileNo(min_fileno_.load());
        }
        LOG(INFO) << "WalManager-" << kId << "-CheckPoint-DeleteFile: " << filename
                  << " min_fileno=" << min_fileno_.load();
    }

    // 日志
    LOG(INFO) << "WalManager-" << kId << "-CheckPoint min_fileno=" << min_fileno_.load()
              << " curr_min_ptr=" << curr_min_ptr << "(" << check_fileno << ":" << FromPtr(curr_min_ptr).offset << ")";
}
////////////////////////////////////////////////////////////////////////////////
void WalManager::Reset() {
    wal_dir_.clear();
    min_fileno_.store(0);

    if (NULL != dest_) {
        dest_->Close();
        delete dest_;
        dest_ = NULL;
    }
    if (NULL != writer_) {
        delete writer_;
        writer_ = NULL;
    }

    if (NULL != batch_writer_) {
        delete batch_writer_;
        batch_writer_ = NULL;
    }

    if (NULL != normal_source_) {
        normal_source_->Close();
        delete normal_source_;
        normal_source_ = NULL;
    }

    if (NULL != retry_source_) {
        retry_source_->Close();
        delete retry_source_;
        retry_source_ = NULL;
    }

    if (NULL != normal_reader_) {
        delete normal_reader_;
        normal_reader_ = NULL;
    }

    if (NULL != retry_reader_) {
        delete retry_reader_;
        retry_reader_ = NULL;
    }
}

bool WalManager::OpenForWrite(bool b_trunc) {
    if (NULL != dest_) {
        dest_->Close();
        delete dest_;
        dest_ = NULL;
    }
    if (NULL != writer_) {
        delete writer_;
        writer_ = NULL;
    }

    FilePtr fp = written_ptr_.load();

    int fd;
    std::string filename = MakeFileName(wal_dir_, kFileNamePrefix, fp.fileno);
    Status s;
    if (b_trunc) {
        s = PosixFile::TruncOpen(filename, &fd);
    } else {
        s = PosixFile::AppendOpen(filename, &fd);
    }
    // added @2019/06/29 by Larry
    sync_file_->update_fd(fd);
    curr_written_fd_ = fd;
    if (!s.ok()) {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf),
                 "WalManager-%d open %s for %s failed: %s written_ptr=%lu fileno=%u offset=%u", kId, filename.c_str(),
                 b_trunc ? "trunc" : "append", s.ToString().c_str(), ToPtr(fp), fp.fileno, fp.offset);
        LOG(ERROR) << log_buf;
        {
            time_t now = time(NULL);
            struct tm time_struct;
            struct tm* pt = localtime_r(&now, &time_struct);
            printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
                   pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, log_buf);
            fflush(stdout);
        }
        return false;
    } else {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf), "WalManager-%d open %s for %s succ. written_ptr=%lu fileno=%u offset=%u",
                 kId, filename.c_str(), b_trunc ? "trunc" : "append", ToPtr(fp), fp.fileno, fp.offset);
        LOG(INFO) << log_buf;
        {
            time_t now = time(NULL);
            struct tm time_struct;
            struct tm* pt = localtime_r(&now, &time_struct);
            printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
                   pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, log_buf);
            fflush(stdout);
        }
    }
    dest_ = new PosixFile(filename, fd);
    if (b_trunc) {
        writer_ = new BlockWriter(dest_, false /* auto_flush*/);
    } else {  // 追加模式: 有偏移
        writer_ = new BlockWriter(dest_, fp.offset, false /* auto_flush*/);
    }
    return true;
}

bool WalManager::OpenForRead(bool retry_read) {
    if (retry_read) {
        if (NULL != retry_source_) {
            retry_source_->Close();
            delete retry_source_;
            retry_source_ = NULL;
        }
        if (NULL != retry_reader_) {
            delete retry_reader_;
            retry_reader_ = NULL;
        }
    } else {
        if (NULL != normal_source_) {
            normal_source_->Close();
            delete normal_source_;
            normal_source_ = NULL;
        }
        if (NULL != normal_reader_) {
            delete normal_reader_;
            normal_reader_ = NULL;
        }
    }

    FilePtr fp;
    if (retry_read) {
        fp = retry_read_ptr_.load();
    } else {
        fp = normal_read_ptr_.load();
    }

    int fd;
    std::string filename = MakeFileName(wal_dir_, kFileNamePrefix, fp.fileno);
    Status s             = PosixFile::ReadOpen(filename, &fd);
    if (!s.ok()) {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf), "%s-Read-WalManager-%d open %s for read failed: %s",
                 retry_read ? "Retry" : "Normal", kId, filename.c_str(), s.ToString().c_str());
        LOG(ERROR) << log_buf;
        {
            time_t now = time(NULL);
            struct tm time_struct;
            struct tm* pt = localtime_r(&now, &time_struct);
            printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
                   pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, log_buf);
            fflush(stdout);
        }
        return false;
    } else {
        char log_buf[kMaxLogSize];
        snprintf(log_buf, sizeof(log_buf), "%s-Read-WalManager-%d open %s for read, offset=%u",
                 retry_read ? "Retry" : "Normal", kId, filename.c_str(), fp.offset);
        LOG(INFO) << log_buf;
        {
            time_t now = time(NULL);
            struct tm time_struct;
            struct tm* pt = localtime_r(&now, &time_struct);
            printf("%04d-%02d-%02d %02d:%02d:%02d %s:%d [%s] %s\n", pt->tm_year + 1900, pt->tm_mon + 1, pt->tm_mday,
                   pt->tm_hour, pt->tm_min, pt->tm_sec, __FILE__, __LINE__, __func__, log_buf);
            fflush(stdout);
        }
    }

    if (retry_read) {
        retry_source_ = new PosixFile(filename, fd);
        retry_reader_ = new BlockReader(retry_source_, NULL, true, fp.offset);
    } else {
        normal_source_ = new PosixFile(filename, fd);
        normal_reader_ =
            new BlockReader(normal_source_, NULL /*Reporter*/, true /*checksum*/, fp.offset /*initial_offset*/);
    }

    return true;
}

void WalManager::WriteCB(uint32_t fileno, uint32_t offset, const Slice& slice) {}

void WalManager::BatchWriteCB(uint32_t fileno, uint32_t offset) {
    // 更新written_offset
    written_ptr_.store(FilePtr(written_ptr_.load().fileno, offset));

    // 更新各集群WalManager的写偏移
    if (b_write_) {
        for (const auto p_wal_manager : read_wal_manager_array) {
            p_wal_manager->UpdateWritePtr(ToPtr(written_ptr_.load()));
        }
    }
}

uint32_t WalManager::FileFinishedCB(uint32_t fileno, PosixFile** dest, Writer** writer) {
    // 文件号递增
    uint32_t _fileno = written_ptr_.load().fileno + 1;
    // 注意: 只有更新written_ptr_后才能打开下个文件!
    written_ptr_.store(FilePtr(_fileno, 0));

    // 更新各集群WalManager的写偏移
    if (b_write_) {
        for (const auto p_wal_manager : read_wal_manager_array) {
            p_wal_manager->UpdateWritePtr(ToPtr(written_ptr_.load()));
        }
    }

    // 离开作用域时会自动解锁halfway_mutex_
    boost::mutex::scoped_lock l(halfway_mutex_);
    // 打开文件截断写入
    OpenForWrite(true /* trunc */);
    // 设置文件指针
    *dest   = dest_;
    *writer = writer_;

    LOG(INFO) << "WalManager-" << kId << " FileFinishedCB: " << fileno << " -> " << _fileno;

    return _fileno;
}

bool WalManager::ReadImpl(xxx::logutil::WalItem* p_item, std::string* scratch, uint32_t fileno, bool retry_read) {
    xxx::logutil::WalItem item;
    Slice record;
    logutil::BlockReader* reader = retry_read ? retry_reader_ : normal_reader_;

    // 调用方确保reader_非空!
    if (reader->ReadRecord(&record, scratch)) {
        if (!(item.ParseFromArray(record.data(), record.size()))) {
            LOG(WARNING) << "WalManager-" << kId << " ReadImpl ParseFromArray failed! size=" << record.size();
            // 注意: 不应该读取scratch的内容!
            item.ParseFromString(std::string(record.data(), record.size()));
        }
    } else {
        return false;
    }
    p_item->set_topic(item.topic());
    p_item->set_payload(item.payload());
    p_item->set_ptr(ToPtr(fileno, static_cast<uint32_t>(reader->LastRecordOffset())));
    p_item->set_app_id(item.app_id());
    return true;
}

void WalManager::ReadSucc(uint32_t fileno) {
    uint32_t offset = static_cast<uint32_t>(normal_reader_->LastRecordEndOffset());
    // 更新read_offset
    normal_read_ptr_.store(FilePtr(fileno, offset));
}

void WalManager::AddSyncWalManager(WalManager* p_wal_manager) {
    if (b_write_) {
        read_wal_manager_array.push_back(p_wal_manager);
    }
}

void WalManager::UpdateWritePtr(uint64_t wirte_ptr) {
    // 读线程同步
    if (!b_write_) {
        written_ptr_.store(FromPtr(wirte_ptr));
    }
}

void WalManager::UpdateMinFileNo(uint32_t min_file_no) {
    // 读线程同步
    if (!b_write_) {
        min_fileno_.store(min_file_no);
    }
}

}  // namespace logutil
