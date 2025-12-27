// Author: Larry Meng

#include "conversion_event.h"

namespace conversion_event {
const char *ConversionEvent::kEventEntryName = "Event";

ConversionEvent::ConversionEvent() : enable_(false) {}

ConversionEvent::~ConversionEvent() {}
////////////////////////////////////////////////////////////////////////////////////////////////////
void ConversionEvent::Init(const vector<EventInfo> &vec) {
    std::shared_ptr<T> read_ptr  = ReadBufferPtr();
    std::shared_ptr<T> write_ptr = WriteBufferPtr();

    read_ptr->reserve(1000);
    write_ptr->reserve(1000);

    read_ptr->clear();
    write_ptr->clear();
    last_loaded_vec_.clear();

    // 往读写缓冲都写入相同的数据
    LoadEvents(vec, read_ptr);
    LoadEvents(vec, write_ptr);
}

void ConversionEvent::Write(const vector<EventInfo> &vec) {
    while (true) {
        // 对缓冲进行写操作
        int iret = WriteBufer(&vec);
        if (0 != iret) {  // 等待
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            continue;
        }
        break;
    }
}

bool ConversionEvent::GetPbEventMsg(uint32_t yy_event_id, Message **pp_msg) {
    std::shared_ptr<T> ptr = ReadBufferPtr();
    auto iter              = ptr->find(yy_event_id);
    if (iter == ptr->end()) {
        // yy_event_id在缓存内不存在
        return false;
    }
    // 实际指针使用的是new对象，不存在野指针的问题
    *pp_msg = iter->second->prototype_msg->New();
    return true;
}

bool ConversionEvent::JudgePbEvent(uint32_t yy_event_id, uint32_t *p_pb_event_id) {
    std::shared_ptr<T> ptr = ReadBufferPtr();
    auto iter              = ptr->find(yy_event_id);
    if (iter == ptr->end()) {
        // yy_event_id在缓存内不存在
        return false;
    }
    *p_pb_event_id = iter->second->event_id;
    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
bool ConversionEvent::WriteBufferImpl(std::shared_ptr<T> write_ptr, std::shared_ptr<T> read_ptr, const void *args) {
    // 目标写缓冲区要保持与当前读缓冲区的一致
    if (!(last_loaded_vec_.empty())) {
        LoadEvents(last_loaded_vec_, write_ptr);
    }

    // 新数据加载到目标写缓冲区
    vector<EventInfo> *p_vec = (vector<EventInfo> *)args;
    LoadEvents(*p_vec, write_ptr);

    // 保存
    last_loaded_vec_ = *p_vec;

    return true;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
void ConversionEvent::LoadEvents(const vector<EventInfo> &vec, std::shared_ptr<T> ptr) {
    for (const auto &iter : vec) {
        if (ptr->find(iter.yy_event_id) != ptr->end()) {
            // 在map中key已存在,先删除
            ptr->erase(iter.yy_event_id);
        }
        // 转换事件状态正常 并且 pb事件处于已审核或者部分审核
        if (CONVERSION_STATUS_NOR == iter.conversion_status &&
            (kEventStatusAllAudited == iter.pb_event_status ||
             kEventStatusPartAudited == iter.pb_event_status)) {  // 添加
            // 生成共享指针
            std::shared_ptr<DynamicProtoItem> p_item = std::make_shared<DynamicProtoItem>();
            p_item->project_id                       = iter.project_id;
            p_item->event_id                         = iter.pb_event_id;

            // A ZeroCopyInputStream backed by an in-memory array of bytes.
            ArrayInputStream raw_input(iter.proto_content.c_str(), iter.proto_content.size());
            // This class converts a stream of raw text into a stream of tokens for the protocol definition parser to
            // parse.
            google::protobuf::io::Tokenizer input(&raw_input, NULL);
            // Implements parsing of protocol definitions (such as .proto files).
            google::protobuf::compiler::Parser parser;

            // 解析proto文件
            if (!parser.Parse(&input, &(p_item->file_desc_proto))) {
                LOG(ERROR) << "Failed to parse proto! yy_event_id=" << iter.yy_event_id
                           << " project_id=" << iter.project_id << " pb_event_id=" << iter.pb_event_id
                           << " pb_content=" << iter.proto_content;
                continue;
            }
            // Set the name in file_desc_proto as Parser::Parse does not do this:
            // Here we walk around a bug in protocol buffers that
            // |Parser::Parse| does not set name (.proto filename) in file_desc_proto.
            if (!p_item->file_desc_proto.has_name()) {
                p_item->file_desc_proto.set_name(ProtoFilename(iter.project_id, iter.pb_event_id));
            }

            // Construct FileDescriptor for the proto file
            p_item->file_desc = p_item->pool.BuildFile(p_item->file_desc_proto);
            if (NULL == p_item->file_desc) {
                LOG(ERROR) << "Failed to get file descriptor from file descriptor! yy_event_id=" << iter.yy_event_id
                           << " project_id=" << iter.project_id << " pb_event_id=" << iter.pb_event_id
                           << " proto=" << p_item->file_desc_proto.DebugString();
                continue;
            }

            // 目标Message: 事件的入口
            p_item->message_desc = p_item->file_desc->FindMessageTypeByName(kEventEntryName);
            if (NULL == p_item->message_desc) {
                LOG(ERROR) << "Failed to get descriptor of entry-message: Event! yy_event_id=" << iter.yy_event_id
                           << " project_id=" << iter.project_id << " pb_event_id=" << iter.pb_event_id
                           << " DebugString(): " << p_item->file_desc->DebugString();
                continue;
            }

            // Create an empty Message object that will hold the result of deserializing
            // a byte array for the proto definition.
            p_item->prototype_msg = p_item->factory.GetPrototype(p_item->message_desc);

            // 新增/覆盖
            ptr->insert(std::make_pair(iter.yy_event_id, p_item));
            LOG(INFO) << "Add/Update Conversion Proto: yy_event_id=" << iter.yy_event_id
                      << " project_id=" << iter.project_id << " pb_event_id=" << iter.pb_event_id;
        }
    }
}

inline string ConversionEvent::ProtoFilename(uint32_t project_id, uint32_t event_id) {
    char sz_buf[100];
    snprintf(sz_buf, sizeof(sz_buf), "%u_%u.proto", project_id, event_id);
    return sz_buf;
}

}  // namespace conversion_event

