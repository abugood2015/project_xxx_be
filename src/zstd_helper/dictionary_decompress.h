// Author: user
#pragma once
#include <stdlib.h>  // free
#include <string.h>  // memset, strcat
#include <zstd.h>
#include <string>

/**
 * @brief 创建解压字典
 *
 * @param `dict_file_name` 字典文件
 *
 * @returns 字典指针
 */
ZSTD_DDict* CreateDDict(const char* dict_file_name);

/**
 * @brief 解压方法
 *
 * @param `in_buff`  解压字符串指针.
 * @param `in_size`  解压字符串大小.
 * @param `ddict`    字典指针.
 * @param `p_result` 保存解压后的数据
 *
 * @returns true: 成功.
 *         false: 失败.
 */
bool ZstdDecompress(const void* in_buff, size_t in_size, const ZSTD_DDict* ddict, std::string* p_result);

