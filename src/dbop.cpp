// Author: LarryMeng, User, User, User.

#include "dbop.h"

#include <utility>

const char *DBOperator::kTableCompressedTopic = "CompressedTopic";
const char *DBOperator::kCTFieldTopic         = "topic";
const char *DBOperator::kCTFieldStatus        = "status";
const char *DBOperator::kCTFieldCreated       = "created";
const char *DBOperator::kCTFieldUpdated       = "updated";

const char *DBOperator::kTableCfgAppidKafka  = "cfg_appid_kafka";
const char *DBOperator::kKBFieldAppid        = "app_id";
const char *DBOperator::kKBFieldDesc         = "desc";
const char *DBOperator::kKBFieldKafkaBrokers = "kafka_brokers";
const char *DBOperator::kKBFieldIsPulsar     = "is_pulsar";
const char *DBOperator::kKBFieldStatus       = "status";
const char *DBOperator::kKBFieldCreated      = "created";
const char *DBOperator::kKBFieldUpdated      = "updated";

const char *DBOperator::kTableCfgTopicAppidKafka           = "cfg_topic_appid_for_mulit_kafka";
const char *DBOperator::kTopicAppidFieldTopic              = "topic";
const char *DBOperator::kTopicAppidFieldAppid              = "app_id";
const char *DBOperator::kTopicAppidFieldKafkaClusterIdList = "kafka_cluster_id_list";
const char *DBOperator::kTopicAppidFieldStatus             = "status";
const char *DBOperator::kTopicAppidFieldCreated            = "created";
const char *DBOperator::kTopicAppidFieldUpdated            = "updated";

const char *DBOperator::kTableFilterLog        = "cfg_filter_log";
const char *DBOperator::kFilterLogFieldAppid   = "app_id";
const char *DBOperator::kFilterLogFieldTopic   = "topic";
const char *DBOperator::kFilterLogFieldRegion  = "region";
const char *DBOperator::kFilterLogFieldRatio   = "ratio";
const char *DBOperator::kFilterLogFieldStatus  = "status";
const char *DBOperator::kFilterLogFieldCreated = "created";
const char *DBOperator::kFilterLogFieldUpdated = "updated";
////////////////////////////////////////////////////////////////////////////////////////////////////
DBOperator *DBBillCenter = NULL;

#define IMPORT_FIELD_BATCH_COUNT 20
#define DEFAULT_APPID "0"

#define RECONN_IF_CLOSE()                   \
    do {                                    \
        if (_conn == NULL) {                \
            int _r = _do_connect();         \
            if (_r != DBOP_SUCC) return _r; \
        }                                   \
    } while (0)

int DBOperator::_do_connect(void) {
    try {
        // _driver = get_driver_instance();
        _conn = _driver->connect(_url.c_str(), _username.c_str(), _password.c_str());
        _conn->setSchema(_database);
        _stmt = _conn->createStatement();

        _stmt->execute("set names utf8");
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

void DBOperator::dbop_set_config(const char *url, const char *username, const char *password, const char *database) {
    _url      = url;
    _username = username;
    _password = password;
    _database = database;
}

int DBOperator::dbop_connect(const char *url, const char *username, const char *password, const char *database) {
    dbop_set_config(url, username, password, database);
    return _do_connect();
}

int DBOperator::dbop_connect() { return _do_connect(); }

int DBOperator::dbop_reconnect() {
    dbop_shutdown();
    return _do_connect();
}

int DBOperator::dbop_shutdown() {
    if (_stmt) {
        _stmt->close();
        delete _stmt;
        _stmt = NULL;
    }
    if (_conn) {
        _conn->close();
        delete _conn;
        _conn = NULL;
    }
    return DBOP_SUCC;
}

void DBOperator::_on_error(int eno) {
    if (eno == 2006 || eno == 2013) dbop_shutdown();
}

unsigned long DBOperator::EscapeString(string &Dst, const char *Src, unsigned long SrcLen) {  // NOLINT
    unsigned long ret = 0;                                                                    // NOLINT
    if (NULL != Src && SrcLen > 0) {
        char *p = (char *)malloc(SrcLen * 2);  // NOLINT
        if (NULL == p) return 0;

        ret    = mysql_escape_string(p, Src, SrcLen);
        p[ret] = '\0';
        Dst    = p;
        free(p);
    }
    return ret;
}

int DBOperator::dbop_get_new_events(string time_field, time_t last_modify_time, bool is_http, evSummarylist_t &cfgs) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        int i_http = is_http ? 0 : 1;
        sql << "SELECT `id`, `uri`,`name`,`topic`, UNIX_TIMESTAMP(`" << time_field
            << "`) AS last_modify_time, `topic_suffix_key`, `topic_suffix_values`, `tcp_topic_add_appid`, `is_common` "
               "FROM cfg_event WHERE `"
            << time_field << "` > FROM_UNIXTIME(" << last_modify_time << ") AND ptype = " << i_http << " ORDER BY `"
            << time_field << "` ASC";

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int i = 1;
            EventSummary elem;
            elem.Event_Id            = res->getInt(i++);
            elem.Uri                 = res->getInt(i++);
            elem.Event_Name          = res->getString(i++);
            elem.Topic               = res->getString(i++);
            elem.Last_Modify         = res->getInt64(i++);
            elem.topic_suffix_key    = res->getString(i++);
            elem.topic_suffix_values = res->getString(i++);
            elem.tcp_topic_add_appid = res->getInt(i++);
            elem.Is_Common           = res->getInt(i++);

            // 获取事件对应的appid
            GetAppidFromEventId(elem.Event_Id, &(elem.app_id));

            cfgs.push_back(elem);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    return DBOP_SUCC;
}

int DBOperator::dbop_get_group_column(int event_id, clnSummarylist_t &clns) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        sql << " SELECT gcol.id, gcol.name, ct.column_type, gcol.ext, gcol.type_id FROM cfg_event_rel cer INNER JOIN "
               "cfg_group grp ON cer.rel_id = grp.id INNER JOIN cfg_group_column gcol ON grp.id = gcol.group_id INNER "
               "JOIN cfg_type ct ON gcol.type_id = ct.id WHERE cer.rel_type = 1 AND cer.event_id = "
            << event_id << " ORDER BY gcol.rel_order";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int i = 1;
            ColumnSummary column;
            column.Column_ID   = res->getInt(i++);
            column.Column_Name = res->getString(i++);
            column.Column_Type = res->getString(i++);
            column.Column_Ext  = res->isNull(i) ? "" : res->getString(i);
            i++;
            column.Type_ID = res->getInt(i++);
            clns.push_back(column);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

int DBOperator::dbop_get_column(int event_id, bool is_test_mode, clnSummarylist_t &clns) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        sql << "SELECT col.id, col.name, ct.column_type, col.ext, col.type_id FROM cfg_event_rel cer INNER JOIN "
               "cfg_column col ON cer.rel_id = col.id INNER JOIN cfg_type ct ON col.type_id = ct.id WHERE cer.rel_type "
               "= 0 AND cer.event_id = "
            << event_id << " AND parent_id = 0 ";
        if (!is_test_mode) sql << " AND cer.status = 1 ";
        sql << " ORDER BY cer.rel_order";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int i = 1;
            ColumnSummary column;
            column.Column_ID   = res->getInt(i++);
            column.Column_Name = res->getString(i++);
            column.Column_Type = res->getString(i++);
            column.Column_Ext  = res->isNull(i) ? "" : res->getString(i);
            i++;
            column.Type_ID = res->getInt(i++);
            clns.push_back(column);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

int DBOperator::dbop_get_subcolumn(int event_id, int column_id, bool is_test_mode, clnSummarylist_t &clns) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        sql << "SELECT col.id, col.name, ct.column_type, col.ext, col.type_id FROM cfg_event_rel cer INNER JOIN "
               "cfg_column col ON cer.rel_id = col.id INNER JOIN cfg_type ct ON col.type_id = ct.id WHERE cer.rel_type "
               "= 0 AND cer.event_id = "
            << event_id << " AND parent_id = " << column_id;
        if (!is_test_mode) sql << " AND cer.status = 1 ";
        sql << " ORDER BY cer.rel_order";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int i = 1;
            ColumnSummary column;
            column.Column_ID   = res->getInt(i++);
            column.Column_Name = res->getString(i++);
            column.Column_Type = res->getString(i++);
            column.Column_Ext  = res->isNull(i) ? "" : res->getString(i);
            i++;
            column.Type_ID = res->getInt(i++);
            clns.push_back(column);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

bool DBOperator::dbop_common_subevent_change(time_t last_modify_time, time_t &new_modify_time) {
    RECONN_IF_CLOSE();
    bool result = false;
    try {
        ostringstream sql;
        sql << "SELECT COUNT(1), MAX(update_time) AS last_modify_time FROM cfg_common_subevent WHERE update_time > "
            << last_modify_time << " AND event_state IN (1, 2)";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        if (res->next()) {
            int count = res->getInt(1);
            if (count > 0) {
                new_modify_time = res->getInt64(2);
                result          = true;
            }
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
    }
    return result;
}

int DBOperator::dbop_get_common_subevents(subEventSet_t &subs, bool is_http) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        // sql << "SELECT c.uri, b.appid, a.common_event_id, a.alone_record FROM cfg_common_subevent AS a INNER JOIN
        // cfg_common_def AS b ON a.common_def_id = b.id INNER JOIN cfg_event AS c ON b.id = c.common_def_id WHERE
        // a.event_state = 1 ";
        sql << "SELECT d.uri, c.appid, a.common_event_id, a.alone_record, a.send_kafka, "
               "a.event_state, a.uid_partition, a.is_one_copy_alone, c.is_filter FROM cfg_common_subevent AS a INNER "
               "JOIN cfg_common_def AS b ON a.common_def_id = b.id INNER JOIN cfg_event_common_relate_new c ON "
               "c.common_def_id = b.id INNER JOIN cfg_event AS d ON d.id = c.event_id WHERE a.event_state in (1, 2) ";
        int i_http = is_http ? 0 : 1;
        sql << "AND d.ptype = " << i_http;
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int i                       = 1;
            int uri                     = res->getInt(i++);
            std::string appid           = res->getString(i++);
            std::string common_event_id = res->getString(i++);
            int alone_record            = res->getInt(i++);
            int send_kafka              = res->getInt(i++);
            int event_state = res->getInt(i++);  // 获取事件状态信息，2为失效，即黑名单事件，需进行过滤
            int uid_partition = res->getInt(i++);  // 新增的字段: 是否按uid分区(kafka)
            int is_one_copy_alone =
                res->getInt(i++);  // 新增的字段: alone_recorder为1时生效，打点子事件只发送一份至kafka
            int is_filter = res->getInt(i++);
            if (subs.find(uri) == subs.end()) {
                subs[uri] = new subEventAppIdMap_t;
            }
            if (subs[uri]->find(appid) == subs[uri]->end()) {
                event_info_set *event_info = new event_info_set;
                event_info->is_filter      = is_filter;
                (*subs[uri])[appid]        = event_info;
            }
            if (event_state == 1) {
                (*subs[uri])[appid]->event_filter_set.insert(common_event_id);
                if (alone_record == 1) (*subs[uri])[appid]->alone_record_set.insert(common_event_id);
                if (send_kafka == 1) (*subs[uri])[appid]->send_new_kafka_set.insert(common_event_id);
                if (1 == uid_partition) {
                    (*subs[uri])[appid]->uid_partition_set.insert(common_event_id);
                }
                if (1 == is_one_copy_alone) {
                    (*subs[uri])[appid]->one_copy_alone_set.insert(common_event_id);
                }
            } else {
                (*subs[uri])[appid]->black_record_set.insert(common_event_id);
            }
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

bool DBOperator::dbop_appid_change(const time_t last_modify_time, time_t *p_new_modify_time) {
    RECONN_IF_CLOSE();
    bool result = false;
    try {
        ostringstream sql;
        sql << "SELECT COUNT(1), UNIX_TIMESTAMP(MAX(create_time)) AS last_modify_time FROM app_common_def WHERE "
               "create_time > FROM_UNIXTIME("
            << last_modify_time << ")";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        if (res->next()) {
            int count = res->getInt(1);
            if (count > 0) {
                *p_new_modify_time = res->getInt64(2);
                result             = true;
            }
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
    }
    return result;
}

int DBOperator::dbop_get_appid(appIdMap_t *p_apps, const time_t last_modify_time) {
    RECONN_IF_CLOSE();
    try {
        ostringstream sql;
        sql << "SELECT app_id, app_name FROM app_common_def WHERE create_time > FROM_UNIXTIME(" << last_modify_time
            << ")";
        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sql.str()));
        while (res->next()) {
            int appid            = res->getInt(1);
            std::string app_name = res->getString(2);
            p_apps->insert(std::make_pair(appid, app_name));
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }
    return DBOP_SUCC;
}

int DBOperator::NewSwitchTopics(time_t *p_last_modify_time, vector<TopicAppidDBuf::TopicInfo> *p_vec,
                                const string &table_name) {
    RECONN_IF_CLOSE();

    time_t _time = 0;
    try {
        char sz_sql[1024];
        snprintf(
            sz_sql, sizeof(sz_sql),
            "SELECT `%s`,`%s`,`%s`,UNIX_TIMESTAMP(`%s`) AS last_modify_time FROM %s WHERE `%s` > FROM_UNIXTIME(%ld) "
            "ORDER BY `%s` ASC",
            kTopicAppidFieldTopic, kTopicAppidFieldKafkaClusterIdList, kTopicAppidFieldStatus, kTopicAppidFieldUpdated,
            table_name.empty() ? kTableCfgTopicAppidKafka : table_name.c_str(), kTopicAppidFieldUpdated,
            *p_last_modify_time, kTopicAppidFieldUpdated);

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            int idx = 1;
            TopicAppidDBuf::TopicInfo info;

            info.topic = res->getString(idx++);
            // info.app_id = res->getInt(idx++);
            {
                string id_list = res->getString(idx++);
                vector<string> tmp_values;
                str_split_by_char(id_list.c_str(), '|', tmp_values);
                for (vector<string>::iterator itor = tmp_values.begin(); itor != tmp_values.end(); itor++) {
                    info.cluster_id_set.insert(atoi(itor->c_str()));
                }
            }
            info.status = res->getInt(idx++);
            _time       = res->getInt(idx++);

            p_vec->push_back(info);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    if (0 != _time) {
        *p_last_modify_time = _time;
    }
    return DBOP_SUCC;
}

int DBOperator::NewFilterLogs(time_t *p_last_modify_time, vector<FilterLog::FilterInfo> *p_vec) {
    RECONN_IF_CLOSE();

    time_t _time = 0;
    try {
        char sz_sql[1024];
        snprintf(sz_sql, sizeof(sz_sql),
                 "SELECT `%s`,`%s`,`%s`,`%s`,`%s`,UNIX_TIMESTAMP(`%s`) AS last_modify_time FROM %s WHERE "
                 "`%s` > FROM_UNIXTIME(%ld) ORDER BY `%s` ASC",
                 kFilterLogFieldAppid, kFilterLogFieldTopic, kFilterLogFieldRegion, kFilterLogFieldRatio,
                 kFilterLogFieldStatus, kFilterLogFieldUpdated,

                 kTableFilterLog, kFilterLogFieldUpdated, *p_last_modify_time, kFilterLogFieldUpdated);

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            int idx = 1;
            FilterLog::FilterInfo info;
            info.app_id = res->getInt(idx++);
            info.topic  = res->getString(idx++);
            info.region = res->getString(idx++);
            info.ratio  = res->getInt(idx++);
            info.status = res->getInt(idx++);
            _time       = res->getInt(idx++);

            p_vec->push_back(info);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    if (0 != _time) {
        *p_last_modify_time = _time;
    }
    return DBOP_SUCC;
}

bool DBOperator::EntranceDiscardRatio(uint32_t *p_val) {
    RECONN_IF_CLOSE();

    try {
        char sz_sql[1024];
        snprintf(sz_sql, sizeof(sz_sql), "SELECT `%s`,`%s` FROM %s WHERE `%s`=%u and `%s`=\"%s\"",

                 kFilterLogFieldRatio, kFilterLogFieldStatus,

                 kTableFilterLog,

                 kFilterLogFieldAppid, xxx::Singleton<EntranceRandomDiscard>::get()->kAppId,

                 kFilterLogFieldTopic, xxx::Singleton<EntranceRandomDiscard>::get()->FullTopic());

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            int idx    = 1;
            int ratio  = res->getInt(idx++);
            int status = res->getInt(idx++);

            if (xxx::Singleton<EntranceRandomDiscard>::get()->kNormalStatus == status) {
                *p_val = ratio;
                return true;
            }
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
    }

    return false;
}

int DBOperator::GetAppidKafkaBrokers(unordered_map<uint32_t, DBOperator::KafkaCluster> *p_map,
                                     const string &table_name) {
    RECONN_IF_CLOSE();

    try {
        char sz_sql[1024];
        snprintf(sz_sql, sizeof(sz_sql), "SELECT `%s`, `%s`,`%s`,`%s` FROM %s WHERE `%s`=%d", kKBFieldAppid,
                 kKBFieldDesc, kKBFieldKafkaBrokers, kKBFieldIsPulsar,
                 table_name.empty() ? kTableCfgAppidKafka : table_name.c_str(), kKBFieldStatus, 0);

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            int idx = 1;
            KafkaCluster cluster;

            cluster.app_id  = res->getInt(idx++);
            cluster.desc    = res->getString(idx++);
            cluster.brokers = res->getString(idx++);
            int is_pulsar   = res->getInt(idx++);
            if (1 == is_pulsar) {
                cluster.is_pulsar = true;
            }
            p_map->insert(std::make_pair(cluster.app_id, cluster));
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    return DBOP_SUCC;
}

int DBOperator::GetAppidFromEventId(int event_id, std::string *p_appid) {
    // 设置默认的appid
    *p_appid = DEFAULT_APPID;

    RECONN_IF_CLOSE();

    try {
        char sz_sql[1024];
        snprintf(sz_sql, sizeof(sz_sql),
                 "SELECT A.app_id FROM app_common_def AS A INNER JOIN cfg_event_params AS B "
                 "ON A.app_name = B.para_value INNER JOIN cfg_event AS C ON B.para_key = C.project WHERE C.id = %d",
                 event_id);

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            *p_appid = std::to_string(res->getInt(1));
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    return DBOP_SUCC;
}

int DBOperator::GetAppidName(vector<AppidNameMapping::MappingItem> *p_vec) {
    RECONN_IF_CLOSE();

    try {
        char sz_sql[1024];
        snprintf(sz_sql, sizeof(sz_sql), "SELECT app_id, app_name FROM app_common_def WHERE cluster_id=1");

        std::auto_ptr<sql::ResultSet> res(_stmt->executeQuery(sz_sql));
        while (res->next()) {
            int idx = 1;
            AppidNameMapping::MappingItem app_info;

            app_info.app_id   = res->getInt(idx++);
            app_info.app_name = res->getString(idx++);
            p_vec->push_back(app_info);
        }
    } catch (sql::SQLException &e) {
        LOG(ERROR) << e.what() << ": " << e.getErrorCode();
        _on_error(e.getErrorCode());
        return DBOP_FAIL;
    }

    return DBOP_SUCC;
}
