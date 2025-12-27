// Author: user
#pragma once
#include <stdlib.h>  // free
#include <string.h>  // memset, strcat
#include <zstd.h>
#include <string>

/**
 * @brief 创建压缩字典
 *
 * @param `dict_file_name` 字典文件
 * @param `c_level`        压缩级别
 *
 * @returns 字典指针
 */
ZSTD_CDict* CreateCDict(const char* dict_file_name, int c_level);

/**
 * @brief 压缩方法
 *
 * @param `in_buff`  压缩字符串指针.
 * @param `in_size`  压缩字符串大小.
 * @param `cdict`    字典指针.
 * @param `p_result` 保存压缩后的数据
 *
 * @returns true: 成功.
 *         false: 失败.
 */
bool ZstdCompress(const void* in_buff, size_t in_size, const ZSTD_CDict* cdict, std::string* p_result);

