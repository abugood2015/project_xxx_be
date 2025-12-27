// Author: LarryMeng, User, User, User.
#pragma once

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include <xxx/singleton.h>
#include <fmt/core.h>
#include <fmt/ranges.h>

#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <boost/make_shared.hpp>
#include <boost/shared_ptr.hpp>

#include "im_common/int_types.h"
#include "im_common/packet.h"
#include "im_common/protocol.h"
#include "tools/base64.h"
#include "tools/strhelper.h"
#include "tools/utility.h"
#include "tools/utils.h"
#include "double_buffering/filter_log.h"
#include "double_buffering/appid_name_mapping.h"

#include "dbop.h"
#include "ipdb/ipdb.h"
#include "kafka_format_helper.h"

#include "global.h"
#include "tools/my_singleton.h"
#include "xxxlive_faker/xxxlive_faker_thread.h"
#include "xxxlive_faker/xxxlive_faker_monitor.h"
#include "double_buffering/xxxlive_fake_user_dbuf.h"

#include "db/mysql_helper.h"
#include "entrance_random_discard.h"

#include "yy_to_pb/event/proto_content_builder.h"

#include "logutil.pb.h"
#include "server_config.pb.h"

using namespace xxx::logutil;  // NOLINT
using namespace xxx::pb3;       // NOLINT

/**
 * @brief 字段类型由字符串转换为枚举
 *
 * @param `inStr` 字符串类型的字段类型
 *
 * @returns 枚举类型的值
 */
inline ColumnType CTStr2Enum(const std::string &inStr) {
    std::string cmpStr = inStr;
    str_replace(cmpStr, " ", "");
    if (strcasecmp(cmpStr.c_str(), "uint8_t") == 0) return Column_Type_Uint8_t;
    if (strcasecmp(cmpStr.c_str(), "uint16_t") == 0) return Column_Type_Uint16_t;
    if (strcasecmp(cmpStr.c_str(), "uint32_t") == 0) return Column_Type_Uint32_t;
    if (strcasecmp(cmpStr.c_str(), "uint64_t") == 0) return Column_Type_Uint64_t;
    if (strcasecmp(cmpStr.c_str(), "double") == 0) return Column_Type_Double;
    if ((strcasecmp(cmpStr.c_str(), "std::string") == 0) || (strcasecmp(cmpStr.c_str(), "string") == 0))
        return Column_Type_String;
    if ((strcasecmp(cmpStr.c_str(), "std::vector<std::string>") == 0) ||
        (strcasecmp(cmpStr.c_str(), "vector<string>") == 0))
        return Column_Type_Vector_String;
    if ((strcasecmp(cmpStr.c_str(), "std::map<std::string,std::string>") == 0) ||
        (strcasecmp(cmpStr.c_str(), "map<string,string>") == 0))
        return Column_Type_Map_String_String;
    if ((strcasecmp(cmpStr.c_str(), "std::vector<struct>") == 0) || (strcasecmp(cmpStr.c_str(), "vector<struct>") == 0))
        return Column_Type_Vector_Struct;

    return Column_Type_Unkown;
}

/**
 * 普通字段在内存的表示(从数据库加载到内存)
 */
struct ColumnConfigBase {
    std::string Name;
    std::string StrType;
    ColumnType Type;
    bool IsUnsigned;
    std::set<std::string> Filters;
    std::set<std::string> SendKafka;
    bool IsCommonFlag;
    bool IsLongSize;
    bool EncodeBase64;
};

struct SubColumnConfigElem : ColumnConfigBase {};

typedef std::vector<SubColumnConfigElem> subcolumnlist_t;

/**
 * 字段(包括普通字段和vector<struct>字段)在内存的表示(数据库加载到内存)
 * 注意: 没有单个struct类型, 只有vecotr<struct>类型.
 */
struct ColumnConfigElem : ColumnConfigBase {
    subcolumnlist_t SubList;  // vecotr<struct>类型时struct内的字段列表
    bool IsSeparate;          // 是否分拆子打点事件作为单独的topic
    std::set<std::string> Suffix_Values;  // 保存事件表中字段`topic_suffix_values`指定的appid集合, 仅对HTTP事件有效.
    bool Is_Appflag_column;  //  是否appid字段
    bool is_uid_field;       // @2019/08/28 by larry: 是否uid字段.
};

typedef std::vector<ColumnConfigElem> columnlist_t;

/**
 * 经过解析后的客户上报的单个通用子打点数据.
 * 就是在定义事件时 vector<struct> 类型字段的 struct 结构.
 */
struct SubColumnResult {
    string SubResult;
    bool isFilter;
    string FlagId;
    bool isSendKafka;
    bool isAloneRecord;
    bool isSendNewKafka;
    // added @2019/08/28 by larry: 该打点子事件是否需要按uid分区(kafka)
    bool is_uid_partition;
    // added @2019/12/19 by user:
    // 当isAloneRecorder为true时生效，打点子事件只发送一份至kafka
    bool is_one_copy_alone;

    SubColumnResult()
        : isFilter(false)
        , isSendKafka(false)
        , isAloneRecord(false)
        , isSendNewKafka(false)
        , is_uid_partition(false)
        , is_one_copy_alone(false) {}
};

/**
 * 经过解析后的客户上报数据
 */
struct ResultCache {
    string Header;
    string Tail;
    string Topic;
    time_t Timestamp;
    string Ip;
    URI_TYPE Uri;
    vector<SubColumnResult> Subs;
    string SubName;
    bool isAllFilter;
    bool needSendKafka;
    bool IsSeparate;
    bool needSendAloneRecord;
    bool needSendNewKafka;
    string AppId;
    bool IsCommonEvent;
    uint32_t uid;              // added @2019/08/28 by larry: 事件(协议)的uid
    bool is_uid_partition;     // added @2019/08/28 by larry:
                               // 该事件(打点子事件)是否按uid分区(kafka)
    string rchannel;           // 新增: 后续流程判断数据来自http_backend或是http_server
    time_t backend_timestamp;  // 新增：添加backend处理数据的时间戳
    string backend_ip;         // 新增：后续流程判断数据来自的backend ip
    bool is_one_copy_alone;    // 新增：判断后续流程是否需要发送两份打点子事件至kafka
    uint64_t uid64;            // 新增：like_user_event uid64位改造
    bool b_uid_switch;         // 新增：like_user_event 是否显示配置uid替换开关
    string region;             // @2020/07/01: 国家
    string event_name;         // @2023/03/13: 事件名称

    // @2023/05/18: yy_to_pb
    uint32_t event_id;                            // yy事件的id
    uint32_t pb_event_id;                         // pb事件id
    std::vector<YYColumnConfigElem> column_list;  // 用于保存解析的字段数据
    string pb_payload;                            // 保存yy转PB后的数据
    bool need_convert_pb;                         // 是否需要yy转pb

    ResultCache()
        : uid(0)
        , is_uid_partition(false)
        , is_one_copy_alone(false)
        , uid64(0)
        , b_uid_switch(false)
        , region("")
        , event_name("")
        , event_id(0)
        , pb_event_id(0)
        , need_convert_pb(false) {}
};

/**
 * 根据定义字段时的扩展域, 保存客户上报事件时单个字段扩展信息.
 */
struct ExtractFieldRt {
    // bool NeedFilter;
    string FlagId;
    bool NeedSendKafka;
    // string TopicSuffix;
    string AppId;        // topic suffix must be a appid/appkey
    uint32_t uid;        // 提取到的uid值
    uint64_t uid64;      // 提取到的uid64值
    uint8_t uid_switch;  // 提取到的uid_switch
    ExtractFieldRt() : NeedSendKafka(false), uid(0), uid64(0), uid_switch(0) {}
};

/**
 * 上报事件(保存在数据库中)在内存的表示
 */
class EventConfigElem {
 public:
    columnlist_t Columnlist;  // 事件内各个字段的定义
    std::string Event_Name;
    URI_TYPE Uri;
    std::string Topic;
    std::string Suffix_Key;
    std::string Suffix_values;
    bool Is_Common;
    subEventAppIdMap_t *Sub_EventID_list;
    bool Is_Filter_Common_Subevent;
    std::string Topic_Appid_Suffix;
    bool Is_Event_Tcp_Topic_Add_Appid;
    bool Is_Http;
    // 增加判断该事件是否需要对uid字段进行改造
    // bool need_modify_uid; // fixed @2022/11/01 by meng: 不应该作为类的成员变量, 因为多线程操作会互相覆盖.
    // added @2020/09/18 by dreamer: 记录每个事件所属的appid
    std::string app_id;

    // @2023/05/18: yy_to_pb
    uint32_t event_id;     // yy事件id
    bool need_convert_pb;  // 用于判断是否需要转化为PB

 public:
    EventConfigElem(const EventSummary &summary, std::string _topic_appid_suffix, bool is_filter, bool is_http)
        : Event_Name(summary.Event_Name)
        , Uri(summary.Uri)
        , Topic(summary.Topic)
        , Suffix_Key(summary.topic_suffix_key)
        , Sub_EventID_list(NULL)
        , Is_Filter_Common_Subevent(is_filter)
        , Topic_Appid_Suffix(_topic_appid_suffix)
        , Is_Http(is_http)
        // , need_modify_uid(false)
        , app_id(summary.app_id)
        , event_id(summary.Event_Id)
        , need_convert_pb(false) {
        Is_Event_Tcp_Topic_Add_Appid = summary.tcp_topic_add_appid == 1;
        Suffix_values                = summary.topic_suffix_values;
        str_replace(Suffix_values, " ", "");
        Is_Common = summary.Is_Common == 1;
    }

    bool ExtractPacketToResultCache(const Unpack &up, ResultCache &result, bool is_test_mode,  // NOLINT
                                    const string &app_id) noexcept;

    /**
     * @brief 根据解析后的数据创建json串
     *
     * @param `result` 解析后的数据
     * @param `p_send_logs` 保存wal数据
     * @param `p_send_newkafkas` 保存发送实时kafka数据
     */
    static void ExtractResultCacheToJSON(ResultCache &result,  // NOLINT
                                         vector<std::shared_ptr<WalItem>> *p_send_logs);

    // @2023/05/18: yy_to_pb
 public:
    /**
     * @brief 将EventConfigElem中的字段数组赋值给ResultCache中的字段数组
     *
     * @param `column_list` 保存字段信息
     */
    void InitYYColumnConfigElem(std::vector<YYColumnConfigElem> *p_column_list) noexcept;

    /**
     * @brief 将ResultCache中的字段數組值序列化為PB string
     *
     * @param `p_result` 保存结果
     */
    void YYSerializeToString(ResultCache *p_result) noexcept;

 private:
    // 如果该字段是uid字段, 则保存uid值到变量 ExtractFieldRt.uid。
    bool ExtractField(const Unpack &up, ColumnConfigBase &configBase, bool is_appflag_column,           // NOLINT
                      bool is_uid_field, stringstream &rt, ExtractFieldRt &exRt, bool need_modify_uid,  // NOLINT
                      int app_id, uint64_t uid, string *p_parsed_str, YYColumnConfigBase *p_yy_elem);
    bool ExtractSubColumns(const Unpack &up, ColumnConfigElem &elem, ResultCache &result,   // NOLINT
                           string &colNameDes, bool need_modify_uid, string *p_parsed_str,  // NOLINT
                           YYColumnConfigElem *p_yy_elem);
    // `p_subs_empty` bool变量, 用于表明events数组的子打点是否为空或者全部拆分. 传入nullptr不做处理.
    static string ExtractUnitToJSON(ResultCache &result, vector<SubColumnResult> &subs, bool new_kafka,  // NOLINT
                                    bool need_send_alone, bool *p_subs_empty);
    static void ClassficattionAloneRecByFlagId(vector<SubColumnResult> &subs_in,                   // NOLINT
                                               map<string, vector<SubColumnResult> *> &subs_out);  // NOLINT
};

// 事件URI与事件在内存表示的映射
typedef std::map<URI_TYPE, EventConfigElem *> evUri2Config_t;

/**
 * 事件配置管理器
 */
class EventConfigManager {
 public:
    EventConfigManager();
    virtual ~EventConfigManager();
    // bool Init(ServerConfigImp *server_config);
    bool Init(xxxHttpBackendConf *server_config);
    bool Updateload();
    EventConfigElem *GetEventConfigElem(URI_TYPE uri);
    void ReleaseEventConfigElem();
    bool IfAppIdValid(int app_id);             // 判断app_id是否有效
    std::string GetAppNameFromId(int app_id);  // 根据app_id获取app_name
    std::string Ip2region(const string &ip);   // 根据IP获取国家信息

 private:
    /**
     * 从数据库加载事件
     *
     * @param `b_first` 是否第一次加载
     *
     * @returns true 成功
     *         false 失败
     */
    bool load(bool b_first);

    bool loadEvent(const EventSummary &summary);
    bool loadColumns(int event_id, EventConfigElem *elem, clnSummarylist_t &clns, bool load_subs);     // NOLINT
    bool loadSubColumns(int event_id, string event_name, int column_id, ColumnConfigElem &colConfig);  // NOLINT
    void updateEventConfig(EventConfigElem *elem);
    void updateSubEventSet(subEventSet_t &subs);  // NOLINT
    void updateAppIdMap(const appIdMap_t &apps);
    // 新增读取IP对应的region信息
    bool ip2region_file_change(const string &path, const time_t &ip2region_last_modify_saved,
                               time_t *ip2region_last_modify);
    void updateIp2region(const string &path);

 public:
    evUri2Config_t *m_mapConfig;
    subEventSet_t *m_subEventSet;
    appIdMap_t *m_appIdMap;

 private:
    time_t m_last_modify;
    time_t m_subevent_last_modify;
    time_t m_appid_last_modify;
    time_t m_ip2region_last_modify;
    time_t topic_appid_last_modify_;  // 话题kafka单独集群信息表的上次修改时间
    time_t filter_log_last_modify_;   // topic随机丢点表的上次修改时间
    bool m_is_http;
    bool m_is_test_mode;
    pthread_rwlock_t m_rwlock;
    pthread_rwlock_t m_region_rwlock;
    bool m_is_filter_common_subevent;
    std::string m_topic_appid_suffix;
    std::string m_ip2region_file_path;
    // 类对象指针
    std::shared_ptr<ipdb::City> m_ip2region;

    // 保存不同区域的topic与kafka集群的映射表
    std::string m_mutil_topic_mapping_cluster_table;
    // 配置项
    xxxHttpBackendConf *p_server_config;

    MySQLHelper mysql_;
    time_t conversion_event_last_ts_;  // YY转换PB事件表的上次修改时间
    time_t pb_event_last_ts_;          // PB事件表的上次修改时间
};
