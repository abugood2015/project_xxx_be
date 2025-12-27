// Author: Larry Meng

#include <stdio.h>

#include <logutil/posix_file.h>
#include <logutil/block_writer.h>
#include <logutil/block_reader.h>
#include <logutil/batch_writer.h>
#include <logutil/singleton.h>

#include <set>
#include <boost/thread/thread.hpp>
#include <boost/bind.hpp>

#include "env.h"
#include "testharness.h"

namespace logutil {

// Construct a string from a number
static std::string NumberString(int n) {
    char buf[50];
    snprintf(buf, sizeof(buf), "%d.", n);
    return std::string(buf);
}

static void WriteCallback(uint32_t fileno, uint32_t offset, const Slice& slice);
static void BatchWriteCallback(uint32_t fileno, uint32_t offset);
static uint32_t FileFinishedCallback(uint32_t fileno, PosixFile** dest,
                                     Writer** writer);

class BatchManager : boost::noncopyable {
 public:
    void Reset() { _Reset(); }
    BatchManager()
        : dest_(NULL)
        , writer_(NULL)
        , source_(NULL)
        , reader_(NULL)
        , batch_writer_(NULL) {
        _Reset();
    }

    ~BatchManager() { DeleteFilePtr(); }

    void set_max_file_size(uint64_t max_file_size) {
        max_file_size_ = max_file_size;
    }
    void create_batch_writer() {
        if (NULL != batch_writer_) {
            delete batch_writer_;
        }
        batch_writer_ = new BatchWriter(fileno_, dest_, writer_, WriteCallback,
                                        BatchWriteCallback,
                                        FileFinishedCallback, max_file_size_);
    }

    // 写文件
    void AddItem(const std::string& msg) {
        uint32_t fileno;
        uint32_t offset;
        ASSERT_OK(batch_writer_->Write(Slice(msg), &fileno, &offset));
    }

    uint32_t get_fileno() const { return fileno_; }

    /**
     * 写时回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 最后写入的偏移(end_offset)
     * `slice` : 每条消息的引用
     */
    void WriteCB(uint32_t fileno, uint32_t offset, const Slice& slice) {
        // printf("WriteCallback fileno=%u offset=%u\n", fileno, offset);
    }
    /**
     * 批量写入后的回调
     *
     * `fileno`: 当前的文件号
     * `offset`: 最后写入的偏移(end_offset)
     */
    void BatchWriteCB(uint32_t fileno, uint32_t offset) {
        // printf("BatchWriteCallback fileno=%u offset=%u\n", fileno, offset);
    }
    /**
     * 文件写满时的回调
     *
     * `fileno`: 当前的文件号
     * `dest`: 用于设置新的指针
     * `writer`: 用于设置新的指针
     *
     * 返回值: 新的文件号
     */
    uint32_t FileFinishedCB(uint32_t fileno, PosixFile** dest,
                            Writer** writer) {
        // 文件号递增
        fileno_ += 1;
        // 重新以手动Flush的方式打开
        ReopenForManuallyFlush(true /*trunc*/);
        // 设置文件指针
        *dest   = dest_;
        *writer = writer_;

        return fileno_;
    }

    // 打开文件以便读取
    void OpenForRead(uint32_t fileno, uint32_t init_offset) {
        if (NULL != source_) {
            source_->Close();
            delete source_;
            delete reader_;
        }

        // 完整的文件名
        std::string file_name = MakeFileName(file_name_prefix_, fileno);
        int fd;
        ASSERT_OK(PosixFile::ReadOpen(file_name, &fd));
        source_ = new PosixFile(file_name, fd);
        reader_ = new BlockReader(source_, NULL /*Reporter*/, true /*checksum*/,
                                  init_offset /*initial_offset*/);
    }

    // 读出一条消息
    std::string Read() {
        std::string scratch;
        Slice record;
        if (reader_->ReadRecord(&record, &scratch)) {
            return record.ToString();
        } else {
            return "EOF";
        }
    }

 protected:
    void DeleteFilePtr() {
        if (NULL != dest_) delete dest_;
        dest_ = NULL;
        if (NULL != writer_) delete writer_;
        writer_ = NULL;

        if (NULL != source_) delete source_;
        source_ = NULL;
        if (NULL != reader_) delete reader_;
        reader_ = NULL;

        if (NULL != batch_writer_) delete batch_writer_;
        batch_writer_ = NULL;
    }
    void _Reset() {
        // 目标文件的前缀
        std::string test_dir;
        ASSERT_OK(test::Env::GetTestDirectory(&test_dir));
        file_name_prefix_ = test_dir + "/batch_writer";
        // 文件号
        fileno_ = 0;

        DeleteFilePtr();

        // 打开文件
        ReopenForManuallyFlush(true /*trunc*/);

        max_file_size_ = 4UL * 1024 * 1024 * 1024;  // 默认是4GB
    }
    // 生成文件名
    static std::string MakeFileName(const std::string& name, uint32_t fileno) {
        char buf[100];
        snprintf(buf, sizeof(buf), "%s.%u", name.c_str(), fileno);
        return buf;
    }

    // 重新以手动Flush的方式打开
    void ReopenForManuallyFlush(bool b_trunc) {
        if (NULL != dest_) {
            dest_->Close();
            delete dest_;
            delete writer_;
        }

        int fd;
        std::string file_name = MakeFileName(file_name_prefix_, fileno_);
        if (b_trunc) {
            ASSERT_OK(PosixFile::TruncOpen(file_name, &fd));
        } else {
            ASSERT_OK(PosixFile::AppendOpen(file_name, &fd));
        }
        dest_   = new PosixFile(file_name, fd);
        writer_ = new BlockWriter(dest_, false /* auto_flush*/);
    }

 protected:
    std::string file_name_prefix_;
    uint32_t fileno_;
    PosixFile* dest_;
    BlockWriter* writer_;
    PosixFile* source_;
    BlockReader* reader_;

    uint64_t max_file_size_;
    BatchWriter* batch_writer_;
};

// 写时回调
void WriteCallback(uint32_t fileno, uint32_t offset, const Slice& slice) {
    Singleton<BatchManager>::instance().WriteCB(fileno, offset, slice);
}

// 批量写入后的回调
void BatchWriteCallback(uint32_t fileno, uint32_t offset) {
    Singleton<BatchManager>::instance().BatchWriteCB(fileno, offset);
}

// 文件写满时的回调
static uint32_t FileFinishedCallback(uint32_t fileno, PosixFile** dest,
                                     Writer** writer) {
    return Singleton<BatchManager>::instance().FileFinishedCB(fileno, dest,
                                                              writer);
}

void ThreadFunc(std::string arr[], int num) {
    for (int idx = 0; idx < num; ++idx) {
        Singleton<BatchManager>::instance().AddItem(arr[idx]);
    }
}
////////////////////////////////////////////////////////////////////////////////
class BatchWriterTest {};
// 检查数据的完整性
TEST(BatchWriterTest, Complete) {
    // 清空上个测试用例的数据(因为是单例不清空会污染)
    Singleton<BatchManager>::instance().Reset();

    // 设置文件最大长度
    Singleton<BatchManager>::instance().set_max_file_size(
        4UL * 1024 * 1024 * 1024);  // 单个文件就够
    // 生成
    Singleton<BatchManager>::instance().create_batch_writer();

    const int kThreadNum = 5;
    const int kMsgNum    = 100000;

    std::string** arr = new std::string*[kThreadNum];
    std::set<std::string> set;

    // 生成不重复的字符串
    int curr_no = 0;
    for (int out_idx = 0; out_idx < kThreadNum; ++out_idx) {
        arr[out_idx] = new std::string[kMsgNum];
        for (int in_idx = 0; in_idx < kMsgNum; ++in_idx) {
            arr[out_idx][in_idx] = NumberString(curr_no);
            set.insert(NumberString(curr_no));
            curr_no += 1;
        }
    }
    ASSERT_EQ(set.size(), static_cast<uint64_t>(kThreadNum * kMsgNum));

    // 并启动线程, 并发写入数据.
    boost::thread_group group;
    for (int idx = 0; idx < kThreadNum; ++idx) {
        group.create_thread(boost::bind(ThreadFunc, arr[idx], kMsgNum));
    }
    group.join_all();

    // 打开文件
    Singleton<BatchManager>::instance().OpenForRead(0 /*fileno*/,
                                                    0 /*init_offset*/);
    // 读取并验证
    while (true) {
        std::string msg = Singleton<BatchManager>::instance().Read();
        // printf("%s\n", msg.c_str());  // debug
        if (std::string("EOF") == msg) {
            break;
        }
        std::set<std::string>::iterator it = set.find(msg);
        ASSERT_TRUE(it != set.end());
        set.erase(it);
    }
    ASSERT_TRUE(set.empty());

    for (int out_idx = 0; out_idx < kThreadNum; ++out_idx) {
        delete[] arr[out_idx];
    }
    delete[] arr;
}

// 检查文件的大小
TEST(BatchWriterTest, FillFull) {
    // 清空上个测试用例的数据(因为是单例不清空会污染)
    Singleton<BatchManager>::instance().Reset();

    // 设置文件最大长度
    Singleton<BatchManager>::instance().set_max_file_size(
        2UL * 1024 * 1024);  // 便于生成多个文件
    // 生成
    Singleton<BatchManager>::instance().create_batch_writer();

    const int kThreadNum = 5;
    const int kMsgNum    = 100000;

    std::string** arr = new std::string*[kThreadNum];
    std::set<std::string> set;

    // 生成不重复的字符串
    int curr_no = 0;
    for (int out_idx = 0; out_idx < kThreadNum; ++out_idx) {
        arr[out_idx] = new std::string[kMsgNum];
        for (int in_idx = 0; in_idx < kMsgNum; ++in_idx) {
            arr[out_idx][in_idx] = NumberString(curr_no);
            set.insert(NumberString(curr_no));
            curr_no += 1;
        }
    }
    ASSERT_EQ(set.size(), static_cast<uint64_t>(kThreadNum * kMsgNum));

    // 并启动线程, 并发写入数据.
    boost::thread_group group;
    for (int idx = 0; idx < kThreadNum; ++idx) {
        group.create_thread(boost::bind(ThreadFunc, arr[idx], kMsgNum));
    }
    group.join_all();

    // 打开文件
    uint32_t fileno = 0;
    Singleton<BatchManager>::instance().OpenForRead(fileno, 0
                                                    /*init_offset*/);
    // 读取并验证
    while (true) {
        std::string msg = Singleton<BatchManager>::instance().Read();
        // printf("%s\n", msg.c_str());  // debug
        if (std::string("EOF") == msg) {
            if (fileno >= Singleton<BatchManager>::instance().get_fileno()) {
                break;
            }
            Singleton<BatchManager>::instance().OpenForRead(++fileno, 0
                                                            /*init_offset*/);
            // 重新读!
            continue;
        }
        std::set<std::string>::iterator it = set.find(msg);
        ASSERT_TRUE(it != set.end());
        set.erase(it);
    }
    ASSERT_TRUE(set.empty());

    for (int out_idx = 0; out_idx < kThreadNum; ++out_idx) {
        delete[] arr[out_idx];
    }
    delete[] arr;
}

}  // namespace logutil

int main(int argc, char** argv) { return logutil::test::RunAllTests(); }
