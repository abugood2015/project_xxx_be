// Author: Meng
#pragma once

#include <butil/logging.h>

#include <map>
#include <string>
#include <vector>
#include <boost/variant.hpp>

#include "global.h"

using std::map;
using std::string;
using std::vector;

/**
 * 上报的渠道
 */
enum {
    REPORT_CHANNEL_BRPC     = 0,  // brpc
    REPORT_CHANNEL_HTTP     = 1,  // http
    REPORT_CHANNEL_YY_TO_PB = 2,  // yy_to_pb
};

/**
 * YY单个基础(即不包括vector<struct>类型)字段
 * name_、type_和is_unsigned_ 在EventConfigElem::InitYYColumnConfigElem()初始化.
 */
struct YYColumnConfigBase {
    string name_;       // 字段名称
    ColumnType type_;   // 字段类型
    bool is_unsigned_;  // 字段是否为unsigned, 在EventConfigElem::InitYYColumnConfigElem()初始化.
    boost::variant<uint8_t, uint16_t, uint32_t, uint64_t, double, string, vector<string>, map<string, string>>
        val_;  // 保存字段值

    // fixed @2023/05/28: 因为上报的字段数量可能少于定义的字段数量，所以不是所有的字段都会进行setXxx()操作。
    // 如果没有事先进行setXxx()操作的话，在BuildPBColumn()函数中调用getXxx()获取字段值时就会coredump!
    // 因此, 需要标识是否进行了初始化.
    bool b_inited_;
    ////////////////////////////////////////////////////////////////////////////
    YYColumnConfigBase() : b_inited_(false) {}
    ////////////////////////////////////////////////////////////////////////////

    // 设置uint8类型字段值
    void setVal(uint8_t val) {
        type_     = Column_Type_Uint8_t;
        val_      = val;
        b_inited_ = true;
    }

    // 设置uint16类型字段值
    void setVal(uint16_t val) {
        type_     = Column_Type_Uint16_t;
        val_      = val;
        b_inited_ = true;
    }

    // 设置uint32类型字段值
    void setVal(uint32_t val) {
        type_     = Column_Type_Uint32_t;
        val_      = val;
        b_inited_ = true;
    }

    // 设置uint64类型字段值
    void setVal(uint64_t val) {
        type_     = Column_Type_Uint64_t;
        val_      = val;
        b_inited_ = true;
    }

    // 设置double类型字段值
    void setVal(double val) {
        type_     = Column_Type_Double;
        val_      = val;
        b_inited_ = true;
    }

    // 设置string类型字段值
    void setVal(const string& val) {
        type_     = Column_Type_String;
        val_      = val;
        b_inited_ = true;
    }

    // 设置vector<string>类型字段值
    void setVal(const vector<string>& val) {
        type_     = Column_Type_Vector_String;
        val_      = val;
        b_inited_ = true;
    }

    // 设置map<string, string>类型字段值
    void setVal(const map<string, string>& val) {
        type_     = Column_Type_Map_String_String;
        val_      = val;
        b_inited_ = true;
    }

    // 获取字段类型
    ColumnType getType() { return type_; }

    // 获取uint8类型字段值
    void getVal(uint8_t* p_val) const {
        if (type_ == Column_Type_Uint8_t) *p_val = boost::get<uint8_t>(val_);
    }

    // 获取uint16类型字段值
    void getVal(uint16_t* p_val) const {
        if (type_ == Column_Type_Uint16_t) *p_val = boost::get<uint16_t>(val_);
    }

    // 获取uint32类型字段值
    void getVal(uint32_t* p_val) const {
        if (type_ == Column_Type_Uint32_t) *p_val = boost::get<uint32_t>(val_);
    }

    // 获取uint64类型字段值
    void getVal(uint64_t* p_val) const {
        if (type_ == Column_Type_Uint64_t) *p_val = boost::get<uint64_t>(val_);
    }

    // 获取double类型字段值
    void getVal(double* p_val) const {
        if (type_ == Column_Type_Double) *p_val = boost::get<double>(val_);
    }

    // 获取string类型字段值
    void getVal(string* p_val) const {
        if (type_ == Column_Type_String) *p_val = boost::get<string>(val_);
    }

    // 获取vector<string>类型字段值
    void getVal(vector<string>* p_val) const {
        if (type_ == Column_Type_Vector_String) *p_val = boost::get<vector<string>>(val_);
    }

    // 获取map<string,string>类型字段值
    void getVal(map<string, string>* p_val) const {
        if (type_ == Column_Type_Map_String_String) *p_val = boost::get<map<string, string>>(val_);
    }

    // 判断是否初始化
    bool IsInited() const { return b_inited_; }
};

// 子字段结构体（继承base结构）
struct YYSubColumnConfigElem : YYColumnConfigBase {};

// YY事件内单个字段(包括普通字段和vector<struct>字段)的表示
struct YYColumnConfigElem : YYColumnConfigBase {
    // vecotr<struct>类型时子字段列表
    // 第一维: vector的大小
    // 第二维: struct的各个字段
    vector<vector<YYSubColumnConfigElem>> sub_list_;
};

// 用于vector<struct>里的子字段转换为PB
struct SubConvertInfo {
    string parent_filed_name;  // 父字段的名称
    int field_idx;             // 字段在struct结构体中的索引下标
    int struct_idx;            // struct结构体在结构体数组vector<struct>中的索引下标
    SubConvertInfo() : parent_filed_name(""), field_idx(0), struct_idx(0) {}
};

