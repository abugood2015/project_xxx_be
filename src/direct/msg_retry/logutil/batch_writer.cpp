// Author: Larry Meng

#include "logutil/batch_writer.h"
#include "logutil/block_format.h"

namespace logutil {

struct BatchWriter::SingleWriter {
    Slice slice;
    Status status;
    bool done;
    uint32_t fileno;
    uint32_t offset;
    boost::condition_variable cv;
};

BatchWriter::BatchWriter(uint32_t fileno, PosixFile* dest, Writer* writer,
                         const WriteCallback& w_cb,
                         const BatchWriteCallback& bw_cb,
                         const FileFinishedCallback& ff_cb,
                         uint64_t max_file_size)
    : curr_fileno_(fileno)
    , dest_(dest)
    , writer_(writer)
    , write_cb_(w_cb)
    , batch_write_cb_(bw_cb)
    , finished_cb_(ff_cb)
    , kMaxFileSize(max_file_size)
    , batch_size_(0) {
    batch_vec_.clear();
}

BatchWriter::~BatchWriter() {}

Status BatchWriter::Write(const Slice& slice, uint32_t* p_fileno,
                          uint32_t* p_offset) {
    SingleWriter w;
    w.slice = slice;
    w.done  = false;

    // 离开本函数会自动解锁mutex_
    boost::mutex::scoped_lock l(mutex_);
    writers_.push_back(&w);
    // batch_size_ += writer_->EstimateMaxSize(slice);
    {
        int len = static_cast<int>(slice.size());
        if (8 == len) {
            batch_size_ += 8;
        } else {
            // batch_size_ +=
            //     (kHeaderSize + kBlockSize * (len / kPhysicalMaxSize) +
            //      (kHeaderSize + len % kPhysicalMaxSize));
            batch_size_ +=
                (kHeaderSize + kBlockSize * (len / kPhysicalMaxSize) +
                 (0 == len % kPhysicalMaxSize
                      ? 0
                      : (kHeaderSize + len % kPhysicalMaxSize)));
        }
    }
    batch_vec_.push_back(&w);
    while (!w.done && &w != writers_.front()) {
        boost::unique_lock<boost::mutex> lock(mutex_, boost::adopt_lock);
        w.cv.wait(lock);
        // 使得`lock`离开作用域后不会解锁mutex_(还处于加锁状态)!!!
        lock.release();
    }
    if (w.done) {
        *p_fileno = w.fileno;
        *p_offset = w.offset;
        return w.status;
    }
    // 只有队首能来到这里且当前处于加锁状态

    SingleWriter* last_writer = writers_.back();  // 此时队列的尾部
    uint64_t tmp_batch_size   = batch_size_;
    batch_size_               = 0UL;
    std::vector<SingleWriter*> tmp_batch_vec;
    tmp_batch_vec.swap(batch_vec_);

    // 解锁:
    // 1) 当前线程可以批量写入文件了,
    // 不会有其它线程进来因为此时队列的首部还是当前线程.
    // 2) 让其它线程进入队列尾部, 然后等待.
    mutex_.unlock();

    // 当前文件已满
    if (dest_->file_size() + tmp_batch_size > kMaxFileSize) {
        curr_fileno_ = finished_cb_(curr_fileno_, &dest_, &writer_);
    }

    // 批量写入
    for (std::vector<SingleWriter*>::iterator iter = tmp_batch_vec.begin();
         iter != tmp_batch_vec.end(); ++iter) {
        (*iter)->status = writer_->AddRecord((*iter)->slice);
        (*iter)->fileno = curr_fileno_;
        (*iter)->offset = writer_->LastRecordEndOffset();
        write_cb_(curr_fileno_, writer_->LastRecordEndOffset(), (*iter)->slice);
    }
    // 统一刷缓存
    dest_->Flush();

    // 重新进入加锁状态, 后面要操作共享资源-队列.
    mutex_.lock();

    // 通知已经批量写入的那帮线程
    while (true) {
        SingleWriter* ready = writers_.front();
        writers_.pop_front();
        if (ready != &w) {
            ready->done = true;
            ready->cv.notify_one();
        }
        if (ready == last_writer) break;
    }
    batch_write_cb_(curr_fileno_, last_writer->offset);

    // Notify new head of write queue
    if (!writers_.empty()) {
        writers_.front()->cv.notify_one();
    }

    // @2019/06/27 added by larry: 当前线程也要补充啊!
    *p_fileno = w.fileno;
    *p_offset = w.offset;
    return w.status;
}

}  // namespace logutil
