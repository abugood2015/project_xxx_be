// Author: Meng
#pragma once

#include <google/protobuf/message.h>
#include <string>

#include "utility.h"

using std::string;

/**
 * 通用工具类.
 * 使用静态成员函数或名字空间内的非成员函数, 尽量不要用裸的全局函数.
 */
class Utils {
 public:
    // (在main函数中)标识数据的渠道
    static char s_rchannel[32];

    /**
     * @brief 获取当前机器的IP
     *
     * @returns ip
     */
    static string LocalIp() { return getlocalip(); }

    /**
     * @brief 将数据量大小转换成直观的字符串
     *
     * @param `size` 数据量大小
     *
     * @returns 给人看的字符串
     */
    static string HumanSize(uint64_t size) {
        char sz_buf[64];
        if (size > 1099511627776UL) {
            snprintf(sz_buf, sizeof(sz_buf), "%.3gTB", size / 1099511627776.0);
        } else if (size > 1073741824UL) {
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

    /**
     * @brief 字符串特殊字符的替换以便符合json标准
     *
     * @param `oriString` 输入字符串
     *
     * @returns 输出字符串
     */
    static std::string string2Json(std::string oriString) {
        std::string os;
        os.reserve(2 * oriString.size());
        for (uint32_t i = 0; i < oriString.size(); ++i) {
            switch (oriString[i]) {
                case '\"':
                    os += "\\\"";
                    break;
                case '\\':
                    os += "\\\\";
                    break;
                case '/':
                    os += "\\/";
                    break;
                case '\b':
                    os += "\\b";
                    break;
                case '\f':
                    os += "\\f";
                    break;
                case '\n':
                    os += "\\n";
                    break;
                case '\r':
                    os += "\\r";
                    break;
                case '\t':
                    os += "\\t";
                    break;
                case '\0':
                    os += "\\\\0";
                    break;
                default:
                    os += oriString[i];
            }
        }
        return os;
    }

 private:
    // Cannot create instance outsides class
    Utils() {}
    ~Utils() {}

    /**
     *  Forbbidan copy and move
     *
     *  @param  that  The object to not move or copy
     */
    Utils(Utils &&that)             = delete;
    Utils(const Utils &that)        = delete;
    Utils &operator=(const Utils &) = delete;
    Utils &operator=(Utils &&)      = delete;
};

