#ifndef UTILITY_H_
#define UTILITY_H_
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <iconv.h>
#include <sys/time.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <string>
#include <vector>
#include <butil/scoped_lock.h>
#include <butil/synchronization/lock.h>

#include <google/protobuf/text_format.h>
#include <google/protobuf/io/coded_stream.h>
#include <google/protobuf/io/zero_copy_stream_impl.h>
#include "im_common/int_types.h"
//#include "threadhelper.h"
#include "md5.h"
#include "strhelper.h"

using namespace std;

typedef std::vector<std::string> Strings;

typedef std::vector<int> Ints;

extern uint64_t get_ticks();

extern std::string timestamptodate(time_t input);

extern bool get_md5(const char *input, string &output, bool upper = false);

extern std::string getlocalip();

extern bool ReadProtoFromTextFile(const std::string &fname, google::protobuf::Message *proto);

class LatencyGuard {
 public:
    LatencyGuard(const std::string &name);
    ~LatencyGuard();

 private:
    std::string name_;
    uint64_t start_msec_;
    uint64_t end_msec_;
};

// 毫秒
extern uint64_t get_current_epoch_millis();

/**
 * @brief 将数据量大小转换成直观的字符串
 *
 * @param `size` 数据量大小
 *
 * @returns 给人看的字符串
 */
extern string HumanSize(uint64_t size);

#endif /* UTILITY_H_ */
