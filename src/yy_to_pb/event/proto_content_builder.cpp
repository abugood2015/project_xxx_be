// Author: Meng
#include "proto_content_builder.h"

ProtoContentBuilder::ProtoContentBuilder() : msg_(nullptr) {}
ProtoContentBuilder::~ProtoContentBuilder() {
    if (msg_) {
        delete msg_;
    }
}

bool ProtoContentBuilder::Init(uint32_t yy_event_id) {
    yy_event_id_ = yy_event_id;
    bool bret    = xxx::Singleton<conversion_event::ConversionEvent>::get()->GetPbEventMsg(yy_event_id, &msg_);
    return bret;
}

void ProtoContentBuilder::SetNorField(const YYColumnConfigBase &elem) { SetFieldImpl(msg_, elem); }

void ProtoContentBuilder::SetRepeatedField(const YYColumnConfigElem &elem) {
    const Descriptor *descriptor = msg_->GetDescriptor();
    const Reflection *reflection = msg_->GetReflection();
    // 获取vector<struct>字段的描述符
    const FieldDescriptor *p_vector = descriptor->FindFieldByName(elem.name_);

    // 遍历vector每个元素
    for (uint32_t idx = 0; idx < elem.sub_list_.size(); idx++) {
        // 添加一个新的嵌套消息
        Message *struct_message = reflection->AddMessage(msg_, p_vector);
        // 遍历struct内的每个字段
        for (const auto &itor : elem.sub_list_[idx]) {
            SetFieldImpl(struct_message, itor);
        }
    }
}
////////////////////////////////////////////////////////////////////////////////
void ProtoContentBuilder::SetFieldImpl(Message *p_message, const YYColumnConfigBase &elem) {
    // fixed @2023/05/28: 避免因未初始化导致的coredump.
    if (!elem.IsInited()) {
        return;
    }

    // API文档：
    // https://protobuf.dev/reference/cpp/api-docs/google.protobuf.message/
    const Descriptor *descriptor = p_message->GetDescriptor();
    const Reflection *reflection = p_message->GetReflection();
    // 获取目标字段的描述符
    const FieldDescriptor *p_field = descriptor->FindFieldByName(elem.name_);
    if (!p_field) {
        LOG(ERROR) << "field_name=" << elem.name_ << " not exist. yy_event_id=" << yy_event_id_;
        return;
    }

    switch (elem.type_) {
        case Column_Type_Uint8_t: {
            uint8_t v_int8;
            elem.getVal(&v_int8);
            // yy to pb: 32位有符号存储
            if (elem.is_unsigned_) {
                reflection->SetInt32(p_message, p_field, v_int8);
            } else {
                reflection->SetInt32(p_message, p_field, static_cast<int8_t>(v_int8));
            }
            break;
        }

        case Column_Type_Uint16_t: {
            uint16_t v_int16;
            elem.getVal(&v_int16);
            // yy to pb: 32位有符号存储
            if (elem.is_unsigned_) {
                reflection->SetInt32(p_message, p_field, v_int16);
            } else {
                reflection->SetInt32(p_message, p_field, static_cast<int16_t>(v_int16));
            }
            break;
        }

        case Column_Type_Uint32_t: {
            uint32_t v_int32;
            elem.getVal(&v_int32);
            // yy to pb: 64位有符号存储
            if (elem.is_unsigned_) {
                reflection->SetInt64(p_message, p_field, v_int32);
            } else {
                reflection->SetInt64(p_message, p_field, static_cast<int32_t>(v_int32));
            }
            break;
        }

        case Column_Type_Uint64_t: {
            uint64_t v_int64;
            elem.getVal(&v_int64);
            // yy to pb
            if (elem.is_unsigned_) {  // 无符号类型(默认)
                // 设置为string类型
                string str = std::to_string(v_int64);
                reflection->SetString(p_message, p_field, str);
            } else {  // 创建yy上报事件时用户须在扩展域指定
                // 64位有符号
                reflection->SetInt64(p_message, p_field, static_cast<int64_t>(v_int64));
            }
            break;
        }

        case Column_Type_String: {
            std::string v_string;
            elem.getVal(&v_string);
            // 设置string类型值
            if (!p_field->is_repeated()) {
                reflection->SetString(p_message, p_field, v_string);
            }
            break;
        }

        case Column_Type_Vector_String: {
            std::vector<std::string> v_vector_str;
            elem.getVal(&v_vector_str);
            if (p_field->is_repeated()) {
                for (const auto &str : v_vector_str) {  // const 引用, 避免复制操作.
                    reflection->AddString(p_message, p_field, str);
                }
            }
            break;
        }

        case Column_Type_Map_String_String: {
            std::map<std::string, std::string> v_map_str_str;
            elem.getVal(&v_map_str_str);
            // yy to pb
            if (p_field->is_map()) {
                for (const auto &iter : v_map_str_str) {  // const 引用, 避免复制操作.
                    Message *p_map_msg               = reflection->AddMessage(p_message, p_field);
                    const Descriptor *map_descriptor = p_map_msg->GetDescriptor();
                    const Reflection *map_reflection = p_map_msg->GetReflection();
                    // set key
                    const FieldDescriptor *p_map_key = map_descriptor->FindFieldByName("key");
                    map_reflection->SetString(p_map_msg, p_map_key, iter.first);
                    // set value
                    const FieldDescriptor *p_map_value = map_descriptor->FindFieldByName("value");
                    map_reflection->SetString(p_map_msg, p_map_value, iter.second);
                }
            }
            break;
        }
        default: {
            LOG(ERROR) << "SetFieldImpl failed! unkown column type=" << elem.type_;
            return;
        }
    }
}
