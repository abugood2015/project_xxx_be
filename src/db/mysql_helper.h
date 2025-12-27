// Author: Meng
#pragma once

#include <xxx/db/mysql/mysql_client.h>
#include <google/protobuf/repeated_field.h>
#include <google/protobuf/util/json_util.h>
#include <fmt/core.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "global.h"
#include "tools/my_singleton.h"
#include "xxxlive_faker/xxxlive_faker_object.h"
#include "double_buffering/conversion_event.h"
#include "wechat_robot/robot.h"
#include "server_config.pb.h"

using std::string;
using std::vector;

/**
 * MySQL助手类.
 */
class MySQLHelper {
 public:
    /**
     * @brief 初始化
     *
     * @param `conf` 数据库配置
     */
    static void Init(const xxx::pb3::MySQLConf &conf) {
        s_conf = conf;
        if (s_conf.db_host().empty()) {
            s_inited = false;
        } else {
            s_inited = true;
            GetClientInstance();
        }
    }

    /**
     * @brief 是否初始化
     *
     * @return true: 已初始化.
     *        false: 未初始化.
     */
    static bool HasInit() { return s_inited; }

    static void PbInit(const xxx::pb3::MySQLConf &conf) {
        const_cast<xxx::pb3::MySQLConf &>(kxxxPbConf) = conf;
        // 需要提前初始化
        GetxxxPbInstance();
    }

    /**
     * @brief 构造函数
     */
    MySQLHelper() {}

    /**
     * @brief 析构函数
     */
    ~MySQLHelper() {}

 public:
    /**
     * @brief 获取新增的xxxLive虚假用户
     *
     * @param `p_last_modify_time` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_vec`       保存数据
     * @param `p_added_num` 保存新增的数量.
     * @param `b_first`     是否首次加载.
     * @param `kMaxNum`     数量的上限, 超过这个阈值不会加载.
     *
     * @return 0: succ.
     *        -1: failed.
     */
    int NewxxxLiveFakerUid(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec, uint32_t *p_added_num,
                            bool b_first, const uint32_t kMaxNum);

    /**
     * @brief 获取所有的xxxLive虚假用户
     *
     * @param `p_all_num` 保存数量.
     *
     * @return 0: succ.
     *        -1: failed.
     */
    int AllxxxLiveFakerUid(uint32_t *p_all_num);

 public:
    /**
     * @brief 获取YY事件转PB事件信息
     *
     * @param `p_vec` 保存数据
     * @param `p_conversion_last_ts` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_pb_last_ts`         调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     *
     * @return true: succ.
     *        false: failed.
     */
    bool NewConversionEvents(vector<conversion_event::EventInfo> *p_vec, time_t *p_conversion_last_ts,
                             time_t *p_pb_last_ts);

    /**
     * @brief 获取YyFe对应的ID
     *
     * @param `ip`   FE的本机IP
     * @param `p_id` FE对应的ID
     *
     * @returns true: 成功.
     *         false: 失败.
     */
    bool GetYyFeId(const string &ip, int *p_id) { return GetFeId(ip, p_id, true); }

    /**
     * @brief 获取PbFe对应的ID
     *
     * @param `ip`   FE的本机IP
     * @param `p_id` FE对应的ID
     *
     * @returns true: 成功.
     *         false: 失败.
     */
    bool GetPbFeId(const string &ip, int *p_id) { return GetFeId(ip, p_id, false); }

 private:
    /**
     * @brief 获取FE对应的ID
     *
     * @param `ip`   FE的本机IP
     * @param `p_id` FE对应的ID
     * @param `b_yy_or_pb` true: yy, false: pb.
     *
     * @returns true: 成功.
     *         false: 失败.
     */
    bool GetFeId(const string &ip, int *p_id, bool b_yy_or_pb);

 private:
    /**
     * @brief 首次获取新增的xxxLive虚假用户
     *
     * @param `p_last_modify_time` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_vec`       保存数据
     * @param `p_added_num` 保存新增的数量.
     * @param `kMaxNum`     数量的上限, 超过这个阈值不会加载.
     *
     * @return 0: succ.
     *        -1: failed.
     */
    int NewxxxLiveFakerUid_OfFirstTime(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec,
                                        uint32_t *p_added_num, const uint32_t kMaxNum);

    /**
     * @brief 非首次获取新增的xxxLive虚假用户
     *
     * @param `p_last_modify_time` 调用前: 上次修改时间, 作为新记录的判断. 调用后: 保存最新的时间.
     * @param `p_vec`       保存数据
     * @param `p_added_num` 保存新增的数量.
     * @param `kMaxNum`     数量的上限, 超过这个阈值不会加载.
     *
     * @return 0: succ.
     *        -1: failed.
     */
    int NewxxxLiveFakerUid_OfNoneFirstTime(time_t *p_last_modify_time, vector<xxxlive_faker::User> *p_vec,
                                            uint32_t *p_added_num, const uint32_t kMaxNum);

 private:
    /**
     * @brief 获取客户端对象的智能指针
     *
     * @return 客户端对象的智能指针
     */
    static std::shared_ptr<xxx::MysqlClient> GetClientInstance() {
        if (s_instance) {
            return s_instance;
        }
        auto manager = xxx::MysqlManager::get();

        xxx::MysqlDbOption option(s_conf.db_host(), s_conf.db_name(), s_conf.db_user(), s_conf.db_passwd(),
                                   s_conf.db_port(), s_conf.timeout(), s_conf.max_retry());

        manager->register_instance("xxx_yy", option);
        // ASSERT_TRUE(reg_res);

        s_instance = manager->get_instance("xxx_yy");

        return s_instance;
    }

    /**
     * @brief 获取xxxPb数据库客户端对象的智能指针
     *
     * @return 客户端对象的智能指针
     */
    static std::shared_ptr<xxx::MysqlClient> GetxxxPbInstance() {
        if (s_xxx_pb_instance) {
            return s_xxx_pb_instance;
        }
        auto manager = xxx::MysqlManager::get();

        xxx::MysqlDbOption option(kxxxPbConf.db_host(), kxxxPbConf.db_name(), kxxxPbConf.db_user(),
                                   kxxxPbConf.db_passwd(), kxxxPbConf.db_port(), kxxxPbConf.timeout(),
                                   kxxxPbConf.max_retry());

        const char *sz_instance_name = "xxx_pb";
        manager->register_instance(sz_instance_name, option);
        s_xxx_pb_instance = manager->get_instance(sz_instance_name);
        if (!s_xxx_pb_instance) {
            MySingleton<WechatQunRobot>::instance().SendImportantAlarm("MySQLHelper",
                                                                       "GetxxxPbInstance return nullptr");
        }
        return s_xxx_pb_instance;
    }

 private:
    // xxxLive虚假用户表
    static const char *kTablexxxLiveFakerUser;
    // 字段
    static const char *kxxxLiveFakerUserFieldUid;
    static const char *kxxxLiveFakerUserFieldStatus;
    static const char *kxxxLiveFakerUserFieldCreated;
    static const char *kxxxLiveFakerUserFieldUpdated;

 private:
    // xxxYY转PB的事件信息配置表
    static const char *kTablePBToYYEventConfig;
    // 字段
    static const char *kPBToYYEventConfigFieldEventId;
    static const char *kPBToYYEventConfigFieldProjectId;
    static const char *kPBToYYEventConfigFieldPBEventId;
    static const char *kPBToYYEventConfigFieldStatus;
    static const char *kPBToYYEventConfigFieldCreated;
    static const char *kPBToYYEventConfigFieldUpdated;

    // Pb事件表
    static const char *kTableEventMeta;
    // 字段
    static const char *kEventFieldProjectId;
    static const char *kEventFieldEventId;
    static const char *kEventFieldFid;
    static const char *kEventFieldProtoContent;
    static const char *kEventFieldStatus;
    static const char *kEventFieldIsEventDeployed;
    static const char *kEventFieldCreated;
    static const char *kEventFieldUpdated;

    // PbFE: machine_id与ip关联表
    static const char *kPbTableMachineId;
    // 字段
    static const char *kPbMachineIdFieldId;
    static const char *kPbMachineIdFieldIp;

    // YyFE: machine_id与ip关联表
    static const char *kYyTableMachineId;
    // 字段
    static const char *kYyMachineIdFieldId;
    static const char *kYyMachineIdFieldIp;

 private:
    // 空格
    static const char kSpaceChar = ' ';
    // 逗号
    static const char kCommaChar = ',';
    // 分隔符
    static const char kSplitChar = '|';

    // 判断记录是否存在的字段名, 作为SQL语句的AS别名.
    static const char *kFieldExist;
    // 更新日期时间的字段名, 作为SQL语句的AS别名.
    static const char *kFieldLastModify;
    // 统计的字段名, 作为SQL语句的AS别名.
    static const char *kFieldCount;

 private:
    // 是否初始化
    static bool s_inited;
    // 配置
    static xxx::pb3::MySQLConf s_conf;
    // 客户端实例的智能指针
    static std::shared_ptr<xxx::MysqlClient> s_instance;

 private:  // PB配置
    // 配置对象
    static const xxx::pb3::MySQLConf kxxxPbConf;
    // 客户端实例的智能指针
    static std::shared_ptr<xxx::MysqlClient> s_xxx_pb_instance;
};

