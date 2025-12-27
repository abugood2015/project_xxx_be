// Author: Larry Meng
#pragma once

#include <google/protobuf/compiler/parser.h>
#include <google/protobuf/descriptor.h>
#include <google/protobuf/descriptor.pb.h>
#include <google/protobuf/dynamic_message.h>
#include <google/protobuf/io/tokenizer.h>
#include <google/protobuf/io/zero_copy_stream_impl_lite.h>
#include <google/protobuf/message.h>

#include <butil/logging.h>

#include <memory>
#include <unordered_map>
#include <string>
#include <vector>
#include <utility>
#include <chrono>  // NOLINT
#include <thread>  // NOLINT

#include "double_buffering_base.h"

using std::string;
using std::unordered_map;
using std::vector;

using google::protobuf::Descriptor;
using google::protobuf::DescriptorPool;
using google::protobuf::DynamicMessageFactory;
using google::protobuf::FieldDescriptor;
using google::protobuf::FileDescriptor;
using google::protobuf::FileDescriptorProto;
using google::protobuf::Message;
using google::protobuf::Reflection;
using google::protobuf::io::ArrayInputStream;

namespace conversion_event {
/**
 * 事件信息
 */
struct EventInfo {
    uint32_t yy_event_id;   // YY事件ID
    uint32_t project_id;    // 项目ID
    uint32_t pb_event_id;   // PB事件ID
    string proto_content;   // proto文件的内容
    int conversion_status;  // 转换事件的状态
    int pb_event_status;    // pb事件的状态
};

/**
 * 动态Proto数据项, 作为双缓冲里unordered_map的value类型.
 */
struct DynamicProtoItem {
    uint32_t project_id;  // PB项目id
    uint32_t event_id;    // PB事件id

    // 用于构建FileDescriptor
    // 单独保存的考虑是: 不能覆盖同名的proto文件, 导致不能更新proto文件.
    DescriptorPool pool;

    FileDescriptorProto file_desc_proto;  // 代表一个完整的.proto文件(存储对.proto文件解析之后的结果)
    const FileDescriptor *file_desc;      // (描述.proto文件中所有的Message)
    const Descriptor *message_desc;       // 代表.proto文件中的目标Message对象
    DynamicMessageFactory factory;        // 包含DynamicMessage的共享信息,析构DynamicMessage时需要用到.
    const Message *prototype_msg;         // the default (prototype) Message of that type.(不可修改的)
};

// 双缓冲里的数据项, key是yy event id, value是动态Proto数据项的共享指针.
using T = unordered_map<uint32_t, std::shared_ptr<DynamicProtoItem>>;

/**
 * 从数据库获取/加载要转换成PB的YY event的信息
 */
class ConversionEvent : public DoubleBufferingBase<T> {
 public:
    // 构造与析构
    ConversionEvent();
    virtual ~ConversionEvent();

    // 设置和获取是否启用YY事件转PB功能
    void SetEnable(bool enable) { enable_ = enable; }
    bool IsEnable() const { return enable_; }

    /**
     * @brief 初始化
     *
     * @param `vec` 要加载的数据
     *
     */
    void Init(const vector<EventInfo> &vec);

    /**
     * @brief 写入操作的封装
     *
     * @param `vec` 要加载的数据
     *
     */
    void Write(const vector<EventInfo> &vec);

    /**
     * @brief 根据yy_event_id信息获取msg对象
     *
     * @param `yy_event_id` 目标事件id
     * @param `pp_msg`      保存生成的Message指针
     *
     * @returns True: event_id存在.
     *         False: event_id不存在.
     */
    bool GetPbEventMsg(uint32_t yy_event_id, Message **pp_msg);

    /**
     * @brief 判断yy_event_id是否存在
     *
     * @param `yy_event_id`   目标事件id
     * @param `p_pb_event_id` 保存对应的pb事件id
     *
     * @returns True: event_id存在.
     *         False: event_id不存在.
     */
    bool JudgePbEvent(uint32_t yy_event_id, uint32_t *p_pb_event_id);

 protected:
    /**
     * @brief 写缓冲的具体处理
     * 纯虚函数, 需要子类实现.
     *
     * @param `write_ptr` 要写入的目标缓冲区
     * @param `read_ptr`  当前读取的缓冲区
     * @param `args`      参数, 由WriteBufer传入.
     *
     * @returns 成功与否, 如果失败则基类不会切换读写缓冲.
     */
    virtual bool WriteBufferImpl(std::shared_ptr<T> write_ptr, std::shared_ptr<T> read_ptr, const void *args);

 private:
    /**
     * @brief 构建proto文件名(不包含路径)
     *
     * @param `project_id` 项目id
     * @param `event_id`   事件id
     *
     * @returns 文件名
     */
    static string ProtoFilename(uint32_t project_id, uint32_t event_id);

    /**
     * @brief 加载数据到某个buffer的具体实现
     *
     * @param `vec` 要加载的数据
     * @param `ptr` 目标缓冲区
     *
     */
    void LoadEvents(const vector<EventInfo> &vec, std::shared_ptr<T> ptr);

 private:
    // 转换事件状态的枚举
    enum ConversionStatusEnum {
        CONVERSION_STATUS_NOR = 0,  // 正常
        CONVERSION_STATUS_DEL = 1,  // 删除
    };
    // pb事件状态的枚举
    static const int kEventStatusDefault     = 0;   // 未审核 (默认值)
    static const int kEventStatusAllAudited  = 1;   // 已审核
    static const int kEventStatusPartAudited = 2;   // 部分审核
    static const int kEventStatusDeleted     = -1;  // 已删除

    // 是否启用压缩功能
    bool enable_;
    // 上次加载的数据
    vector<EventInfo> last_loaded_vec_;
    // 事件的入口, 固定的Message名称.
    static const char *kEventEntryName;
};

}  // namespace conversion_event

