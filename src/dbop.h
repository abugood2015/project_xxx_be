// Author: LarryMeng, User, User, User.
#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <butil/logging.h>

#include <xxx/singleton.h>
#include <mysql/mysql.h>
#include <cppconn/driver.h>
#include <cppconn/exception.h>
#include <cppconn/resultset.h>
#include <cppconn/statement.h>

#include <map>
#include <set>
#include <string>
#include <vector>
#include <unordered_map>

#include "im_common/int_types.h"
#include "double_buffering/topic_appid_dbuf.h"
#include "double_buffering/filter_log.h"
#include "double_buffering/appid_name_mapping.h"
#include "tools/strhelper.h"
#include "entrance_random_discard.h"

using namespace std;  // NOLINT

#ifndef DBOP_SUCC
#define DBOP_SUCC 0
#endif

#ifndef DBOP_FAIL
#define DBOP_FAIL -1
#endif

/**
 * 上报事件(数据库)的表示
 */
struct EventSummary {
    int Event_Id;
    std::string Event_Name;
    URI_TYPE Uri;
    std::string Topic;
    time_t Last_Modify;
    std::string topic_suffix_key;
    std::string topic_suffix_values;
    int tcp_topic_add_appid;
    int Is_Common;
    // added @2020/09/18 by dreamer: 记录每个事件所属的appid
    std::string app_id;
};
typedef std::vector<EventSummary> evSummarylist_t;

/**
 * 事件字段(包括vector<struct>类型)的表示
 */
struct ColumnSummary {
    int Column_ID;
    string Column_Name;
    string Column_Type;
    string Column_Ext;
    int Type_ID;
};
typedef std::vector<ColumnSummary> clnSummarylist_t;

/**
 * 子打点事件的集合
 */
struct event_info_set {
    std::set<std::string> event_filter_set;
    std::set<std::string> alone_record_set;
    std::set<std::string> send_new_kafka_set;
    // added by mawj @2019/07/23：存储黑名单列表
    std::set<std::string> black_record_set;
    // added by mawj @2019/07/23：增加白名单过滤的开关，为1则启用白名单过滤
    int is_filter;
    // added @2019/08/28 by larry: 保存需要按uid分区(kafka)的打点子事件
    std::set<std::string> uid_partition_set;
    // added @2019/12/19 by user: 当alone_recorder为1时生效，打点子事件只发送一份至kafka
    std::set<std::string> one_copy_alone_set;
};
// App与子打点事件集合的映射
// key  : appid
// value: 子打点事件集合
typedef std::map<string, event_info_set *> subEventAppIdMap_t;
// 事件与子打点事件的映射
// key: 通用上报事件的事件uri
typedef std::map<URI_TYPE, subEventAppIdMap_t *> subEventSet_t;
// App映射表
// key  : appid
// value: app_name
typedef std::map<int, std::string> appIdMap_t;

class DBOperator {
 public:
    std::string _url;
    std::string _username;
    std::string _password;
    std::string _database;
    std::string ErrorMsg;

 protected:
    sql::Driver *_driver;
    sql::Connection *_conn;
    sql::Statement *_stmt;

 public:
    DBOperator() : _driver(NULL), _conn(NULL), _stmt(NULL) { _driver = get_driver_instance(); }
    ~DBOperator() { dbop_shutdown(); }

    void dbop_set_config(const char *url, const char *username, const char *password, const char *database);

    int dbop_connect(const char *url, const char *username, const char *password, const char *database);

    int dbop_connect();

    int dbop_shutdown();

    unsigned long EscapeString(string &Dst, const char *Src, unsigned long SrcLen);  // NOLINT

 public:
    int dbop_get_new_events(string time_field, time_t last_modify_time, bool is_http, evSummarylist_t &cfgs);  // NOLINT
    int dbop_get_group_column(int event_id, clnSummarylist_t &clns);                                           // NOLINT
    int dbop_get_column(int event_id, bool is_test_mode, clnSummarylist_t &clns);                              // NOLINT
    int dbop_get_subcolumn(int event_id, int column_id, bool is_test_mode, clnSummarylist_t &clns);            // NOLINT
    bool dbop_common_subevent_change(time_t last_modify_time, time_t &new_modify_time);                        // NOLINT
    int dbop_get_common_subevents(subEventSet_t &subs, bool is_http);                                          // NOLINT
    bool dbop_appid_change(const time_t last_modify_time, time_t *p_new_modify_time);
    int dbop_get_appid(appIdMap_t *p_apps, const time_t last_modify_time);

    /**
     * @brief 获取新增的切换topic列表
     *
     * @param `p_last_modify_time` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_vec` 保存数据
     * @param `table_name` 指定表名(用于多区域配置)
     *
     * @returns DBOP_SUCC 成功
     *          DBOP_FAIL 失败
     */
    int NewSwitchTopics(time_t *p_last_modify_time, vector<TopicAppidDBuf::TopicInfo> *p_vec, const string &table_name);

    /**
     * @brief 获取新增的过滤日志信息
     *
     * @param `p_last_modify_time` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_vec` 保存数据
     *
     * @returns DBOP_SUCC 成功
     *          DBOP_FAIL 失败
     */
    int NewFilterLogs(time_t *p_last_modify_time, vector<FilterLog::FilterInfo> *p_vec);

    /**
     * @brief 获取入口处随机丢弃比例
     *
     * @param `p_val` 在成功的情况下获取丢弃的比例值
     *
     * @returns true  存在记录并获取成功
     *          false 不存在记录或获取失败
     */
    bool EntranceDiscardRatio(uint32_t *p_val);

    /**
     * @brief 获取appid-kakfa集群列表
     *
     * @param `p_map` 保存数据, 其中key是app_id.
     * @param `table_name` 指定表名(用于多区域配置)
     *
     * @returns DBOP_SUCC 成功
     *          DBOP_FAIL 失败
     */
    struct KafkaCluster {
        uint32_t app_id;
        string desc;
        string brokers;
        bool is_pulsar;
        KafkaCluster() : is_pulsar(false) {}
    };
    int GetAppidKafkaBrokers(unordered_map<uint32_t, KafkaCluster> *p_map, const string &table_name);

    /**
     * @brief 根据event_id获取对应的app_id
     *
     * @param `event_id` 需要获取app_id的事件id.
     * @param `p_appid`  保存app_id值.
     *
     * @returns DBOP_SUCC 成功
     *          DBOP_FAIL 失败
     */
    int GetAppidFromEventId(int event_id, std::string *p_appid);

    /**
     * @brief 获取app_id和app_name的映射关系
     *
     * @param `p_vec` 保存数据.
     *
     * @returns DBOP_SUCC 成功
     *          DBOP_FAIL 失败
     */
    int GetAppidName(vector<AppidNameMapping::MappingItem> *p_vec);

 protected:
    int _do_connect(void);
    int dbop_reconnect();
    void _on_error(int eno);

 private:
    // 压缩话题信息表
    static const char *kTableCompressedTopic;
    // 字段
    static const char *kCTFieldTopic;
    static const char *kCTFieldStatus;
    static const char *kCTFieldCreated;
    static const char *kCTFieldUpdated;

    // kafka集群信息表
    static const char *kTableCfgAppidKafka;
    // 字段
    static const char *kKBFieldAppid;
    static const char *kKBFieldDesc;
    static const char *kKBFieldKafkaBrokers;
    static const char *kKBFieldIsPulsar;
    static const char *kKBFieldStatus;
    static const char *kKBFieldCreated;
    static const char *kKBFieldUpdated;

    // 要切换topic与app_id对应的信息表
    static const char *kTableCfgTopicAppidKafka;
    // 字段
    static const char *kTopicAppidFieldTopic;
    static const char *kTopicAppidFieldAppid;
    static const char *kTopicAppidFieldKafkaClusterIdList;
    static const char *kTopicAppidFieldStatus;
    static const char *kTopicAppidFieldCreated;
    static const char *kTopicAppidFieldUpdated;

    // topic随机丢点表
    static const char *kTableFilterLog;
    // 字段
    static const char *kFilterLogFieldAppid;
    static const char *kFilterLogFieldTopic;
    static const char *kFilterLogFieldRegion;
    static const char *kFilterLogFieldRatio;
    static const char *kFilterLogFieldStatus;
    static const char *kFilterLogFieldCreated;
    static const char *kFilterLogFieldUpdated;
};

extern DBOperator *DBBillCenter;
