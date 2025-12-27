#include "utility.h"
#include <butil/logging.h>

uint64_t get_ticks() {
    static struct timeval startup;
    static bool once = true;
    static butil::Mutex mutex;
    static timeval now;

    std::unique_lock<butil::Mutex> lock(mutex);

    if (once) {
        once = false;
        gettimeofday(&startup, NULL);
    }

    gettimeofday(&now, NULL);

    int64_t r = 1000 * ((int64_t)now.tv_sec - (int64_t)startup.tv_sec);
    r += ((int64_t)now.tv_usec - (int64_t)startup.tv_usec) / 1000;
    if (r < 0) r = 0;

    return (uint64_t)r;
}

std::string timestamptodate(time_t input) {
    char buf[128];
    time_t in = input;
    struct tm p;
    /*static butil::Mutex mutex;
    std::unique_lock<butil::Mutex> lock(mutex);*/
    (void)localtime_r(&in, &p);
    sprintf(buf, "%04d-%02d-%02d %02d:%02d:%02d", 1900 + p.tm_year, p.tm_mon + 1, p.tm_mday, p.tm_hour, p.tm_min,
            p.tm_sec);
    std::string result = buf;
    return result;
}

bool get_md5(const char *input, string &output, bool upper) {
    if (!input) return false;

    md5_state_t state;
    md5_init(&state);
    md5_append(&state, (const md5_byte_t *)input, strlen(input));
    md5_byte_t digest[16];
    md5_finish(&state, digest);
    str_to_hex(digest, 16, output);
    str_replace(output, " ", "");
    if (upper)
        str_upper(output);
    else
        str_lower(output);

    return true;
}

string getlocalip() {
    struct ifaddrs *ifAddrStruct = NULL;
    struct ifaddrs *ifa          = NULL;
    void *tmpAddrPtr             = NULL;

    string ip;
    string ip_intr;
    getifaddrs(&ifAddrStruct);

    for (ifa = ifAddrStruct; ifa != NULL; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr) {
            continue;
        }
        if (ifa->ifa_addr->sa_family == AF_INET) {  // check it is IP4
            // is a valid IP4 Address
            tmpAddrPtr                          = &((struct sockaddr_in *)ifa->ifa_addr)->sin_addr;
            char addressBuffer[INET_ADDRSTRLEN] = {0};
            inet_ntop(AF_INET, tmpAddrPtr, addressBuffer, INET_ADDRSTRLEN);
            // 生产线网卡命名没有规则，通过判断非内网ip来取
            if (strncmp(addressBuffer, "192.168", 7) == 0 || strncmp(addressBuffer, "10.", 3) == 0 ||
                strncmp(addressBuffer, "172.", 4) == 0) {
                ip_intr = addressBuffer;
            } else if (strncmp(addressBuffer, "127.", 4) == 0) {
                continue;
            } else {
                ip = addressBuffer;
                if (!ip.empty()) break;
            }
        } else if (ifa->ifa_addr->sa_family == AF_INET6) {  // check it is IP6
            // is a valid IP6 Address
            // tmpAddrPtr=&((struct sockaddr_in6 *)ifa->ifa_addr)->sin6_addr;
            // char addressBuffer[INET6_ADDRSTRLEN];
            // inet_ntop(AF_INET6, tmpAddrPtr, addressBuffer, INET6_ADDRSTRLEN);
            // printf("%s IP Address %s\n", ifa->ifa_name, addressBuffer);
        }
    }
    if (ifAddrStruct != NULL) freeifaddrs(ifAddrStruct);
    if (ip.empty() && !ip_intr.empty())  // 无外网ip时，用内网ip代替
        ip = ip_intr;
    return ip;
}

bool ReadProtoFromTextFile(const std::string &fname, google::protobuf::Message *proto) {
    int fd = open(fname.c_str(), O_RDONLY);
    CHECK_NE(fd, -1) << "File not found:" << fname;
    google::protobuf::io::FileInputStream *input = new google::protobuf::io::FileInputStream(fd);
    bool success                                 = google::protobuf::TextFormat::Parse(input, proto);
    delete input;
    close(fd);

    return success;
}

LatencyGuard::LatencyGuard(const std::string &name) {
    name_ = name;
    struct timeval time_value;
    gettimeofday(&time_value, NULL);
    start_msec_ = ((uint64_t)time_value.tv_sec) * 1000 + ((time_value.tv_usec) / 1000);
}
LatencyGuard::~LatencyGuard() {
    struct timeval time_value;
    gettimeofday(&time_value, NULL);
    end_msec_ = ((uint64_t)time_value.tv_sec) * 1000 + ((time_value.tv_usec) / 1000);
    LOG(INFO) << name_ << " latency=" << (end_msec_ - start_msec_) << "ms";
}

uint64_t get_current_epoch_millis() {
    struct timeval time_value;
    gettimeofday(&time_value, NULL);
    uint64_t ret = ((uint64_t)time_value.tv_sec) * 1000 + ((time_value.tv_usec) / 1000);
    return ret;
}

string HumanSize(uint64_t size) {
    char sz_buf[64];
    if (size > 1073741824UL) {
        snprintf(sz_buf, sizeof(sz_buf), "%.3gGB", size / 1073741824.0);
    } else if (size > 1048576) {
        snprintf(sz_buf, sizeof(sz_buf), "%.3gMB", size / 1048576.0);
    } else if (size > 1024) {
        snprintf(sz_buf, sizeof(sz_buf), "%.3gKB", size / 1024.0);
    } else {
        snprintf(sz_buf, sizeof(sz_buf), "%luB", size);
    }
    return string(sz_buf);
}
////////////////////////////////////////////////////////////////////////////////////////////////////

