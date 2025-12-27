// Author: Larry Meng

#include "logutil/util.h"

#include <algorithm>

#include "logutil/posix_file.h"

namespace logutil {

bool ConsumeDecimalNumber(Slice* in, uint64_t* val) {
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

// Owned filenames have the form:
//    path/(wal|succ|failed).[0-9]+
bool ParseFileName(const std::string& fname, uint64_t* number, const char* prefix) {
    Slice rest(fname);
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

Status GetSortedFile(const std::string& path, const char* prefix, VectorLog* p_vec, uint32_t* p_max_fileno) {
    std::vector<std::string> all_files;
    const Status status = PosixFile::GetChildren(path, &all_files);
    if (!status.ok()) {
        return status;
    }
    p_vec->reserve(all_files.size());
    uint32_t curr_max_fileno = 0;
    for (std::vector<std::string>::iterator iter = all_files.begin(); iter != all_files.end(); ++iter) {
        uint64_t number;
        if (ParseFileName(*iter, &number, prefix)) {
            // p_vec->push_back(LogFile(*iter, static_cast<uint32_t>(number)));
            // 包含路径!
            p_vec->push_back(
                LogFile(MakeFileName(path, prefix, static_cast<uint32_t>(number)), static_cast<uint32_t>(number)));
            if (number > curr_max_fileno) {
                curr_max_fileno = number;
            }
        }
    }
    *p_max_fileno = curr_max_fileno;
    std::sort(p_vec->begin(), p_vec->end());
    return status;
}

uint64_t ToPtr(uint32_t fileno, uint32_t offset) { return ((uint64_t)fileno) << 32 | offset; }
uint64_t ToPtr(const FilePtr& fp) { return ToPtr(fp.fileno, fp.offset); }
FilePtr FromPtr(uint64_t ptr) {
    FilePtr fp;
    fp.fileno = static_cast<uint32_t>(ptr >> 32);
    fp.offset = static_cast<uint32_t>(ptr & 0xFFFFFFFF);
    return fp;
}

std::string MakeFileName(const std::string& dir, const char* prefix, uint32_t fileno) {
    char buf[100];
    snprintf(buf, sizeof(buf), "%s/%s.%u", dir.c_str(), prefix, fileno);
    return buf;
}
std::string MakeFileName(const std::string& dir, const char* filename) {
    char buf[100];
    snprintf(buf, sizeof(buf), "%s/%s", dir.c_str(), filename);
    return buf;
}

}  // namespace logutil
