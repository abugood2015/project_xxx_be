// Author: Meng

#include "mysql_helper.h"

const char *MySQLHelper::kTablexxxLiveFakerUser        = "xxxVirtualUid";
const char *MySQLHelper::kxxxLiveFakerUserFieldUid     = "uid";
const char *MySQLHelper::kxxxLiveFakerUserFieldStatus  = "status";
const char *MySQLHelper::kxxxLiveFakerUserFieldCreated = "created";
const char *MySQLHelper::kxxxLiveFakerUserFieldUpdated = "updated";

const char *MySQLHelper::kTablePBToYYEventConfig          = "PbToYyEventConfig";
const char *MySQLHelper::kPBToYYEventConfigFieldEventId   = "yy_event_id";
const char *MySQLHelper::kPBToYYEventConfigFieldProjectId = "project_id";
const char *MySQLHelper::kPBToYYEventConfigFieldPBEventId = "pb_event_id";
const char *MySQLHelper::kPBToYYEventConfigFieldStatus    = "status";
const char *MySQLHelper::kPBToYYEventConfigFieldCreated   = "created";
const char *MySQLHelper::kPBToYYEventConfigFieldUpdated   = "updated";

const char *MySQLHelper::kTableEventMeta            = "EventMeta";
const char *MySQLHelper::kEventFieldProjectId       = "project_id";
const char *MySQLHelper::kEventFieldEventId         = "event_id";
const char *MySQLHelper::kEventFieldFid             = "fid";
const char *MySQLHelper::kEventFieldProtoContent    = "proto_content";
const char *MySQLHelper::kEventFieldStatus          = "status";
const char *MySQLHelper::kEventFieldIsEventDeployed = "is_event_deployed";
const char *MySQLHelper::kEventFieldCreated         = "created";
const char *MySQLHelper::kEventFieldUpdated         = "updated";

const char *MySQLHelper::kPbTableMachineId   = "FeMachineId";
const char *MySQLHelper::kPbMachineIdFieldId = "id";
const char *MySQLHelper::kPbMachineIdFieldIp = "ip";

const char *MySQLHelper::kYyTableMachineId   = "YyFeMachineId";
const char *MySQLHelper::kYyMachineIdFieldId = "id";
const char *MySQLHelper::kYyMachineIdFieldIp = "ip";

const char *MySQLHelper::kFieldExist      = "EXIST";
const char *MySQLHelper::kFieldLastModify = "last_modify_time";
const char *MySQLHelper::kFieldCount      = "count";

bool MySQLHelper::s_inited = false;
xxx::pb3::MySQLConf MySQLHelper::s_conf;
std::shared_ptr<xxx::MysqlClient> MySQLHelper::s_instance = nullptr;

const xxx::pb3::MySQLConf MySQLHelper::kxxxPbConf;
std::shared_ptr<xxx::MysqlClient> MySQLHelper::s_xxx_pb_instance = nullptr;
////////////////////////////////////////////////////////////////////////////////////////////////////
int MySQLHelper::NewxxxLiveFakerUid(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec,
                                     uint32_t *p_added_num, bool b_first, const uint32_t kMaxNum) {
    // 首次是批量加载, 否则加载的时间会很慢.
    if (b_first) {
        return NewxxxLiveFakerUid_OfFirstTime(p_last_modify_time, p_vec, p_added_num, kMaxNum);
    } else {
        return NewxxxLiveFakerUid_OfNoneFirstTime(p_last_modify_time, p_vec, p_added_num, kMaxNum);
    }
}

int MySQLHelper::AllxxxLiveFakerUid(uint32_t *p_all_num) {
    auto client = GetClientInstance();
    mysqlpp::StoreQueryResult res;

    // SQL
    string sql = fmt::format(
        "SELECT count(*) AS `{}` "
        "FROM `{}` "
        "WHERE `{}` = {}",

        kFieldCount,              //
        kTablexxxLiveFakerUser,  //
        kxxxLiveFakerUserFieldStatus, xxxlive_faker::STATUS_NOR);
    // 查询
    client->query(sql, &res);

    // 结果
    *p_all_num = atoi(res[0][kFieldCount].c_str());

    return 0;
}
////////////////////////////////////////////////////////////////////////////////
bool MySQLHelper::NewConversionEvents(vector<conversion_event::EventInfo> *p_vec, time_t *p_conversion_last_ts,
                                      time_t *p_pb_last_ts) {
    time_t last_conversion_ts = 0;
    time_t last_pb_ts         = 0;

    // 查询语句
    std::string sql = fmt::format(
        "SELECT A.`{}`,A.`{}`,A.`{}`,A.`{}` as conversion_status,B.`{}`,B.`{}` as pb_event_status,"
        "UNIX_TIMESTAMP(A.`{}`) AS last_conversion_ts, UNIX_TIMESTAMP(B.`{}`) AS last_pb_ts "
        "FROM `{}` AS A INNER JOIN `{}` AS B ON A.`{}`=B.`{}` AND A.`{}`=B.`{}` "
        "WHERE (A.`{}`>FROM_UNIXTIME({}) OR B.`{}`>FROM_UNIXTIME({}))",
        // A表字段
        kPBToYYEventConfigFieldEventId, kPBToYYEventConfigFieldProjectId, kPBToYYEventConfigFieldPBEventId,
        kPBToYYEventConfigFieldStatus,
        // B表字段
        kEventFieldProtoContent, kEventFieldStatus,
        // 时间戳字段
        kPBToYYEventConfigFieldUpdated, kEventFieldUpdated,

        // A表表名
        kTablePBToYYEventConfig,
        // B表表名
        kTableEventMeta,
        // 联合条件
        kPBToYYEventConfigFieldProjectId, kEventFieldProjectId, kPBToYYEventConfigFieldPBEventId, kEventFieldEventId,

        // where条件
        kPBToYYEventConfigFieldUpdated, *p_conversion_last_ts, kEventFieldUpdated, *p_pb_last_ts);

    auto client = GetxxxPbInstance();
    mysqlpp::StoreQueryResult res;
    client->query(sql, &res);

    for (size_t idx = 0; idx < res.num_rows(); idx++) {
        conversion_event::EventInfo info;

        info.yy_event_id       = res[idx][kPBToYYEventConfigFieldEventId];
        info.project_id        = res[idx][kPBToYYEventConfigFieldProjectId];
        info.pb_event_id       = res[idx][kPBToYYEventConfigFieldPBEventId];
        info.conversion_status = res[idx]["conversion_status"];
        info.pb_event_status   = res[idx]["pb_event_status"];
        info.proto_content     = string(res[idx][kEventFieldProtoContent]);

        time_t tmp_conversion_ts = res[idx]["last_conversion_ts"];
        time_t tmp_pb_ts         = res[idx]["last_pb_ts"];
        // 目的：从更新的记录当中获取最大值！
        if (last_conversion_ts < tmp_conversion_ts) {
            last_conversion_ts = tmp_conversion_ts;
        }
        // 目的：从更新的记录当中获取最大值！
        if (last_pb_ts < tmp_pb_ts) {
            last_pb_ts = tmp_pb_ts;
        }

        p_vec->push_back(info);
    }

    // 必须增加条件 *p_conversion_last_ts < last_conversion_ts 的原因：
    // SQL语句中新增记录的判断条件 A.`{}`>FROM_UNIXTIME({}) OR B.`{}`>FROM_UNIXTIME({})
    // 因为是 OR，所以更新记录在A表的值未必比 p_conversion_last_ts 大，
    // 因为有可能它在B表值满足判断条件B.`{}`>FROM_UNIXTIME({})。
    if (0 != last_conversion_ts && *p_conversion_last_ts < last_conversion_ts) {
        *p_conversion_last_ts = last_conversion_ts;
    }
    // 因为是 OR，所以更新记录在B表的值未必比 p_pb_last_ts 大，
    // 因为有可能它在A表值满足判断条件A.`{}`>FROM_UNIXTIME({})。
    if (0 != last_pb_ts && *p_pb_last_ts < last_pb_ts) {
        *p_pb_last_ts = last_pb_ts;
    }

    // 举个例子：
    // 某个事件在B表的`updated`值是三天前的，在A表的`updated`则是现在。
    // 那么，last_pb_ts（即举例事件在B表的`updated`值）未必比 *p_pb_last_ts 大！

    return true;
}

bool MySQLHelper::GetFeId(const string &ip, int *p_id, bool b_yy_or_pb) {
    // yy
    auto client = GetClientInstance();
    if (!b_yy_or_pb) {  // pb
        auto client = GetxxxPbInstance();
    }

    // 具体的查询
    string sql = fmt::format("SELECT `{}` FROM `{}` WHERE `{}`=\"{}\"", kYyMachineIdFieldId, kYyTableMachineId,
                             kYyMachineIdFieldIp, xxx::EscapeString(ip).c_str());
    if (!b_yy_or_pb) {  // pb
        sql = fmt::format("SELECT `{}` FROM `{}` WHERE `{}`=\"{}\"", kPbMachineIdFieldId, kPbTableMachineId,
                          kPbMachineIdFieldIp, xxx::EscapeString(ip).c_str());
    }
    mysqlpp::StoreQueryResult res;
    client->query(sql, &res);
    // 存在记录
    if (res.num_rows() > static_cast<size_t>(0)) {
        *p_id = res[0][0];
        return true;
    }

    // 否则表示不存在, 则插入记录, id自动增加.
    sql = fmt::format("INSERT INTO `{}`(`{}`) VALUES(\"{}\")", kYyTableMachineId, kYyMachineIdFieldIp,
                      xxx::EscapeString(ip).c_str());
    if (!b_yy_or_pb) {  // pb
        sql = fmt::format("INSERT INTO `{}`(`{}`) VALUES(\"{}\")", kPbTableMachineId, kPbMachineIdFieldIp,
                          xxx::EscapeString(ip).c_str());
    }

    uint64_t auto_incid;
    int32_t insert_code = client->insert(sql, &auto_incid);
    if (0 != insert_code) {
        return false;
    }
    *p_id = auto_incid;

    return true;
}
////////////////////////////////////////////////////////////////////////////////
int MySQLHelper::NewxxxLiveFakerUid_OfFirstTime(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec,
                                                 uint32_t *p_added_num, const uint32_t kMaxNum) {
    auto client = GetClientInstance();
    mysqlpp::StoreQueryResult res;
    *p_added_num = 0;

    // 加载上限
    uint32_t total_num = 0;
    bool b_enough      = false;

    // 批量获取，避免对数据库造成压力，也避免数据包超过MySQL的max_package_size。
    const int kMaxBulkNum = 10000;

    // 一批一批地获取
    while (true) {
        // SQL
        string sql = fmt::format(
            "SELECT `{}`, `{}`, UNIX_TIMESTAMP(`{}`) AS `{}` "
            "FROM `{}` "
            "WHERE `{}` > FROM_UNIXTIME({}) "
            "ORDER BY `{}` ASC "
            "LIMIT {} ",

            kxxxLiveFakerUserFieldUid, kxxxLiveFakerUserFieldStatus, kxxxLiveFakerUserFieldUpdated, kFieldLastModify,
            kTablexxxLiveFakerUser,                              //
            kxxxLiveFakerUserFieldUpdated, *p_last_modify_time,  //
            kxxxLiveFakerUserFieldUpdated,                       //
            kMaxBulkNum);

        // 查询
        client->query(sql, &res);

        // 遍历
        time_t _time = 0;
        for (size_t idx = 0; idx < res.num_rows(); ++idx) {
            xxxlive_faker::User user;

            user.uid    = strtoull(res[idx][kxxxLiveFakerUserFieldUid].c_str(), NULL, 10);
            user.status = atoi(res[idx][kxxxLiveFakerUserFieldStatus].c_str());
            _time       = atoi(res[idx][kFieldLastModify].c_str());
            if (xxxlive_faker::STATUS_NOR == user.status) {
                *p_added_num += 1;
            }

            // 首次加载时，不加载删除状态的记录，减少内存。
            if (xxxlive_faker::STATUS_NOR == user.status) {
                p_vec->push_back(user);
                total_num += 1;
            }

            // added @2022/11/23 by meng: 考虑到内存占用，不够是否删除状态，只要超过了上限就得停止！
            if (total_num >= kMaxNum) {
                b_enough = true;
                LOG(INFO) << "Load xxxLiveFaker exceed limit=" << kMaxNum;
                break;
            }
        }  // for
        if (0 != _time) {
            *p_last_modify_time = _time;
        }

        // 获取完毕
        if (static_cast<int>(res.num_rows()) < kMaxBulkNum || b_enough) {
            break;
        }
    }  // while

    return 0;
}

int MySQLHelper::NewxxxLiveFakerUid_OfNoneFirstTime(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec,
                                                     uint32_t *p_added_num, const uint32_t kMaxNum) {
    auto client = GetClientInstance();
    mysqlpp::StoreQueryResult res;
    *p_added_num = 0;

    // 加载上限
    uint32_t total_num = 0;
    bool b_enough      = false;

    // 当前时间戳
    time_t now_ts = butil::gettimeofday_s();

    // 一批一批地获取
    while (true) {
        // fixed@2022/12/11: 加上 `updated` < 某个时间，作用是降低扫描数据表的数据量。
        // LIMIT 限制在这个SQL语句起不到限制扫描数据量的作用，因为有 ORDER BY。
        time_t fragment_max =
            *p_last_modify_time + MySingleton<global::Global>::instance().xxxLiveFakerLoadTsFragment();

        // SQL
        string sql = fmt::format(
            "SELECT `{}`, `{}`, UNIX_TIMESTAMP(`{}`) AS `{}` "
            "FROM `{}` "
            "WHERE `{}` >= FROM_UNIXTIME({}) "
            "AND `{}` < FROM_UNIXTIME({}) "
            "ORDER BY `{}` ASC ",

            kxxxLiveFakerUserFieldUid, kxxxLiveFakerUserFieldStatus, kxxxLiveFakerUserFieldUpdated, kFieldLastModify,
            kTablexxxLiveFakerUser,                              //
            kxxxLiveFakerUserFieldUpdated, *p_last_modify_time,  //
            kxxxLiveFakerUserFieldUpdated, fragment_max,         //
            kxxxLiveFakerUserFieldUpdated);

        // 查询
        client->query(sql, &res);

        // 在指定的时间范围内`updated`值都一样
        // 为什么需要单独的查询？因为如果`updated`值都一样，那么*p_last_modify_time就不会改变，
        // 上面的查询条件是 `updated` >= FROM_UNIXTIME(*p_last_modify_time)，就会进入无限循环。
        bool b_updated_all_the_same = false;
        if (res.num_rows() > 0) {
            time_t start_updated = atoi(res[0][kFieldLastModify].c_str());
            time_t ended_updated = atoi(res[res.num_rows() - 1][kFieldLastModify].c_str());
            if (start_updated == ended_updated) {
                b_updated_all_the_same = true;
                *p_last_modify_time    = start_updated;
                // 获取`updated`等于该值的所有记录
                sql = fmt::format(
                    "SELECT `{}`, `{}`, UNIX_TIMESTAMP(`{}`) AS `{}` "
                    "FROM `{}` "
                    "WHERE `{}` = FROM_UNIXTIME({}) ",

                    kxxxLiveFakerUserFieldUid, kxxxLiveFakerUserFieldStatus, kxxxLiveFakerUserFieldUpdated,
                    kFieldLastModify,
                    kTablexxxLiveFakerUser,  //
                    kxxxLiveFakerUserFieldUpdated, *p_last_modify_time);
                client->query(sql, &res);
            }
        }

        // 遍历
        time_t _time = 0;
        for (size_t idx = 0; idx < res.num_rows(); ++idx) {
            xxxlive_faker::User user;

            user.uid    = strtoull(res[idx][kxxxLiveFakerUserFieldUid].c_str(), NULL, 10);
            user.status = atoi(res[idx][kxxxLiveFakerUserFieldStatus].c_str());
            _time       = atoi(res[idx][kFieldLastModify].c_str());
            if (xxxlive_faker::STATUS_NOR == user.status) {
                *p_added_num += 1;
            }

            p_vec->push_back(user);
            total_num += 1;

            // added @2022/11/23 by meng: 考虑到内存占用，不够是否删除状态，只要超过了上限就得停止！
            if (total_num >= kMaxNum) {
                b_enough = true;
                LOG(INFO) << "Load xxxLiveFaker exceed limit=" << kMaxNum;
                break;
            }
        }  // for
        if (0 != _time) {
            *p_last_modify_time = _time;
        } else {
            *p_last_modify_time = fragment_max;
        }
        if (b_updated_all_the_same) {  // 避免无限循环查询
            *p_last_modify_time += 1;
        }

        // 获取完毕
        if (*p_last_modify_time >= now_ts || b_enough) {
            break;
        }
    }  // while

    return 0;
}

