// Author: Meng
#pragma once

#include <google/protobuf/descriptor.h>
#include <google/protobuf/descriptor.pb.h>
#include <google/protobuf/message.h>
#include <google/protobuf/compiler/parser.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/io/tokenizer.h>
#include <google/protobuf/io/zero_copy_stream_impl_lite.h>

#include <xxx/singleton.h>
#include <butil/logging.h>
#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>
#include <fmt/core.h>

#include <string>
#include <map>

#include "global.h"
#include "yy_event.h"
#include "wechat_robot/robot.h"
#include "double_buffering/conversion_event.h"

using google::protobuf::Descriptor;
using google::protobuf::DescriptorPool;
using google::protobuf::DescriptorProto;
using google::protobuf::DynamicMessageFactory;
using google::protobuf::EnumDescriptorProto;
using google::protobuf::EnumValueDescriptorProto;
using google::protobuf::FieldDescriptor;
using google::protobuf::FieldDescriptorProto;
using google::protobuf::FileDescriptor;
using google::protobuf::FileDescriptorProto;
using google::protobuf::Message;
using google::protobuf::Reflection;
using google::protobuf::io::ArrayInputStream;

using std::map;
using std::string;
using std::vector;

/**
 * Pb内容构建器
 */
class ProtoContentBuilder {
 public:
    ProtoContentBuilder();
    ~ProtoContentBuilder();

    /**
     * @brief proto content类初始化
     *
     * @param `yy_event_id` 需要构建proto content的yy event id
     *
     * @returns true: 能获取到事件id
     *         false: 说明事件yy-to-pb开关被动态关闭了！
     */
    bool Init(uint32_t yy_event_id);

    /**
     * @brief 通过反射设置pb普通字段
     *
     * @param `elem` 对应的YY普通字段结构体
     */
    void SetNorField(const YYColumnConfigBase& elem);

    /**
     * @brief 通过反射设置pb数组字段
     *
     * @param `elem` 对应的YY vector<struct>字段结构体
     */
    void SetRepeatedField(const YYColumnConfigElem& elem);

    /**
     * @brief 序列化为proto_content
     *
     * @param `p_content` 保存proto_content
     */
    void SerializeToString(string* p_content) { msg_->SerializeToString(p_content); }

 private:
    /**
     * @brief 设置message字段值
     *
     * @param `p_message`  需要设置的pb message
     * @param `elem`       对应的YY普通字段结构体
     */
    void SetFieldImpl(Message* p_message, const YYColumnConfigBase& elem);

 private:
    Message* msg_;
    uint32_t yy_event_id_;
};

