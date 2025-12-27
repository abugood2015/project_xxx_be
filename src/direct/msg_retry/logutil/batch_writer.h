// Author: Larry Meng
//
// 多线程批量写入

#pragma once

#include <deque>
#include <vector>
#include <boost/thread/mutex.hpp>
#include <boost/thread/condition_variable.hpp>

#include "logutil/slice.h"
#include "logutil/status.h"
#include "logutil/writer.h"
#include "logutil/posix_file.h"

namespace logutil {

class BatchWriter {
 public:
    /**
     * 写时的回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 写入的偏移(end_offset)
     * `slice` : 每条消息的引用
     */
    // typedef void (*WriteCallback)(uint32_t fileno, uint32_t offset, const Slice& slice);
    using WriteCallback = std::function<void(uint32_t fileno, uint32_t offset, const Slice& slice)>;

    /**
     * 批量写入后的回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 最后写入的偏移(end_offset)
     */
    // typedef void (*BatchWriteCallback)(uint32_t fileno, uint32_t offset);
    using BatchWriteCallback = std::function<void(uint32_t fileno, uint32_t offset)>;

    /**
     * 文件写满时的回调
     *
     * `fileno`: 当前的文件号
     * `dest`: 用于设置新的指针
     * `writer`: 用于设置新的指针
     *
     * 返回值: 新的文件号
     */
    // typedef uint32_t (*FileFinishedCallback)(uint32_t fileno, PosixFile** dest, Writer** writer);
    using FileFinishedCallback = std::function<uint32_t(uint32_t fileno, PosixFile** dest, Writer** writer)>;

    /**
     * @brief 构造函数
     *
     * @param [fileno]: 文件号
     * @param [dest]: 文件指针
     * @param [writer]: 写入器指针(手动Flush模式)
     * @param [w_cb]: 写时回调
     * @param [bw_cb]: 批量写入后的回调
     * @param [ff_cb]: 文件写满时的回调
     * @param [max_file_size]: 文件的最大值
     */
    BatchWriter(uint32_t fileno, PosixFile* dest, Writer* writer, const WriteCallback& w_cb,
                const BatchWriteCallback& bw_cb, const FileFinishedCallback& ff_cb, uint64_t max_file_size);

    ~BatchWriter();

    /**
     * @brief 写入, 支持多线程调用.
     *
     * @param [slice]: 要写入的数据
     * @param [p_fileno]: 写入的文件号
     * @param [p_offset]: 写入的偏移(end_offset)
     *
     * @return 成功或失败
     */
    Status Write(const Slice& slice, uint32_t* p_fileno, uint32_t* p_offset);

    // 中途更改
    void set_writer(PosixFile* dest, Writer* writer) {
        dest_   = dest;
        writer_ = writer;
    }

 private:
    // 禁止拷贝和赋值
    BatchWriter(const BatchWriter&);
    BatchWriter& operator=(const BatchWriter&);

    uint32_t curr_fileno_;

    PosixFile* dest_;
    Writer* writer_;

    WriteCallback write_cb_;
    BatchWriteCallback batch_write_cb_;
    FileFinishedCallback finished_cb_;

    const uint64_t kMaxFileSize;
    uint64_t batch_size_;

    boost::mutex mutex_;
    struct SingleWriter;
    std::deque<SingleWriter*> writers_;
    std::vector<SingleWriter*> batch_vec_;
};

}  // namespace logutil

