// Author: LarryMeng, User, User, User.

#include "event_config_manager.h"

#include <utility>

#define MAX_VECTOR_STRUCT_SIZE 10000
// uid的字段名
#define UID_FIELD_NAME "uid"
// uid64的字段名
#define UID64_FIELD_NAME "uid64"
// uid替换开关字段名(uint8_t类型)
#define UID_SWITCH_FIELD_NAME "uid_replace_switch"
// 修改uid64的like_user_event Uri
#define LIKE_COMMON_URI 512001
// 修改uid64的xxx_server_event Uri
#define xxx_SERVER_URI 259270

// xxxLive的通用上报事件 Uri
#define xxxLIVE_COMMON_URI 269057
// event_info 字段名
#define EVENT_INFO_FIELD_NAME "event_info"
// xxxLive虚假用户的标识
#define xxxLIVE_FAKER_FLAG "xxxlive_faker_xxx_w2iqfkogquc3y8umb6da"

bool EventConfigElem::ExtractField(const Unpack &up, ColumnConfigBase &configBase, bool is_appflag_column,
                                   bool is_uid_field, stringstream &rt, ExtractFieldRt &exRt, bool need_modify_uid,
                                   int app_id, uint64_t uid, string *p_parsed_str, YYColumnConfigBase *p_yy_elem) {
    // 当uri为like_user_event或xxx_server_event且为uid字段时需对字段操作进行修改
    if (!need_modify_uid || !is_uid_field) {
        rt << "\"" << configBase.Name << "\":";
    }
    switch (configBase.Type) {
        case Column_Type_Uint8_t: {
            uint8_t v_int8;
            up >> v_int8;
            if (configBase.IsUnsigned)
                rt << (int)v_int8;  // NOLINT
            else
                rt << (int)static_cast<int8_t>(v_int8);  // NOLINT
            if (is_appflag_column) {
                ostringstream os;
                if (configBase.IsUnsigned)
                    os << v_int8;
                else
                    os << static_cast<int8_t>(v_int8);
                exRt.AppId = os.str();
            }
            // 增加判断: 当需对uid64改造且该字段为uid替换开关字段时记录该字段的值.
            if (need_modify_uid && 0 == strcmp(configBase.Name.c_str(), UID_SWITCH_FIELD_NAME)) {
                exRt.uid_switch = v_int8;
            }
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                if (configBase.IsUnsigned) {
                    *p_parsed_str +=
                        fmt::format("name={} type={} value={}\n", configBase.Name, "Uint8", static_cast<int>(v_int8));
                } else {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Int8",
                                                 static_cast<int>(static_cast<int8_t>(v_int8)));
                }
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_int8);
            }
            break;
        }

        case Column_Type_Uint16_t: {
            uint16_t v_int16;
            up >> v_int16;
            if (configBase.IsUnsigned)
                rt << v_int16;
            else
                rt << static_cast<int16_t>(v_int16);
            if (is_appflag_column) {
                ostringstream os;
                if (configBase.IsUnsigned)
                    os << v_int16;
                else
                    os << static_cast<int16_t>(v_int16);
                exRt.AppId = os.str();
            }
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                if (configBase.IsUnsigned) {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Uint16", v_int16);
                } else {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Int16",
                                                 static_cast<int16_t>(v_int16));
                }
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_int16);
            }
            break;
        }

        case Column_Type_Uint32_t: {
            uint32_t v_int32;
            up >> v_int32;
            if (!need_modify_uid || !is_uid_field) {
                if (configBase.IsUnsigned)
                    rt << v_int32;
                else
                    rt << static_cast<int32_t>(v_int32);
            }
            if (is_appflag_column) {
                ostringstream os;
                if (configBase.IsUnsigned)
                    os << v_int32;
                else
                    os << static_cast<int32_t>(v_int32);
                exRt.AppId = os.str();
            }
            // added @2019/08/28 by larry: 提取uid字段的值
            if (is_uid_field) {
                exRt.uid = v_int32;
            }
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                if (configBase.IsUnsigned) {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Uint32", v_int32);
                } else {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Int32",
                                                 static_cast<int32_t>(v_int32));
                }
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_int32);
            }
            break;
        }

        case Column_Type_Uint64_t: {
            uint64_t v_int64;
            up >> v_int64;
            if (configBase.IsUnsigned)
                rt << "\"" << v_int64 << "\"";
            else
                rt << static_cast<int64_t>(v_int64);
            if (is_appflag_column) {
                ostringstream os;
                if (configBase.IsUnsigned)
                    os << v_int64;
                else
                    os << static_cast<int64_t>(v_int64);
                exRt.AppId = os.str();
            }
            // 增加判断: 当需对uid64改造且该字段为uid64时记录uid64字段的值.
            if (need_modify_uid && 0 == strcmp(configBase.Name.c_str(), UID64_FIELD_NAME)) {
                exRt.uid64 = v_int64;
            }
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                if (configBase.IsUnsigned) {
                    *p_parsed_str += fmt::format("name={} type={} value=\"{}\"\n", configBase.Name, "Uint64", v_int64);
                } else {
                    *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Int64",
                                                 static_cast<int64_t>(v_int64));
                }
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_int64);
            }
            break;
        }

        case Column_Type_Double: {
            double v_double;
            up >> v_double;
            rt << v_double;
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                *p_parsed_str += fmt::format("name={} type={} value={}\n", configBase.Name, "Double", v_double);
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_double);
            }
            break;
        }

        case Column_Type_String: {
            std::string v_string;
            if (configBase.IsLongSize)
                v_string = up.pop_varstr32();
            else
                up >> v_string;
            if (configBase.EncodeBase64)
                v_string = base64_encode((const unsigned char *)v_string.c_str(), v_string.size());
            rt << "\"" << Utils::string2Json(v_string) << "\"";
            if (configBase.IsCommonFlag) exRt.FlagId = v_string;
            if (configBase.SendKafka.count(v_string) > 0) exRt.NeedSendKafka = true;
            if (is_appflag_column) exRt.AppId = v_string;
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                string type_str("String");
                if (configBase.IsLongSize) {
                    type_str += "-LongSize";
                }
                if (configBase.EncodeBase64) {
                    type_str += "-EncodeBase64";
                }
                *p_parsed_str += fmt::format("name={} type={} value=\"{}\"\n", configBase.Name, type_str, v_string);
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_string);
            }
            break;
        }

        case Column_Type_Vector_String: {
            std::vector<std::string> v_vector_str;
            unmarshal_container(up, std::back_inserter(v_vector_str));
            rt << "[";
            for (std::vector<std::string>::iterator vec_itor = v_vector_str.begin(); vec_itor != v_vector_str.end();
                 vec_itor++) {
                if (vec_itor != v_vector_str.begin()) rt << ",";
                rt << "\"" << Utils::string2Json(*vec_itor) << "\"";
            }
            rt << "]";
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                *p_parsed_str +=
                    fmt::format("name={} type={} value={}\n", configBase.Name, "Vector_String", v_vector_str);
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_vector_str);
            }
            break;
        }

        case Column_Type_Map_String_String: {
            std::map<std::string, std::string> v_map_str_str;
            unmarshal_container(up, std::inserter(v_map_str_str, v_map_str_str.end()));
            rt << "{";
            for (std::map<std::string, std::string>::iterator map_itor = v_map_str_str.begin();
                 map_itor != v_map_str_str.end(); map_itor++) {
                if (map_itor != v_map_str_str.begin()) rt << ",";
                rt << "\"" << Utils::string2Json(map_itor->first) << "\":\"" << Utils::string2Json(map_itor->second)
                   << "\"";
            }
            // added @2022/11/01 by meng: 对xxxLive虚假用户增加标识
            if (MySingleton<global::Global>::instance().xxxLiveFakerSwitch() && 60 == app_id &&
                xxxLIVE_COMMON_URI == Uri && 0 == strcmp(configBase.Name.c_str(), EVENT_INFO_FIELD_NAME)) {
                // 累加
                MySingleton<xxxlive_faker::xxxLiveFakerMonitor>::instance().AddxxxLiveCount();
                // 判断
                if (MySingleton<dbuf::xxxLiveFakeUserDBuf>::instance().JudgeExist(uid)) {
                    // 累加
                    MySingleton<xxxlive_faker::xxxLiveFakerMonitor>::instance().AddJudgeCount();
                    if (!(v_map_str_str.empty())) {
                        rt << ",";
                    }
                    rt << "\"" << xxxLIVE_FAKER_FLAG << "\":\"1\"";
                }
            }
            rt << "}";
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                *p_parsed_str +=
                    fmt::format("name={} type={} value={}\n", configBase.Name, "Map_String_String", v_map_str_str);
            }
            if (p_yy_elem) {
                p_yy_elem->setVal(v_map_str_str);
            }
            break;
        }
        default: {
            LOG(WARNING) << "unpack failed, unkown column type:" << configBase.Type;
            // 测试环境
            if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                string info =
                    fmt::format("{}=> {} <= unkown column type({})!", *p_parsed_str, configBase.Name, configBase.Type);
                MySingleton<debug_log::LogManager>::instance().PushFailDebug(Uri, Event_Name, app_id, info);
            }
            return false;
        }
    }
    return true;
}

bool EventConfigElem::ExtractPacketToResultCache(const Unpack &up, ResultCache &result, bool is_test_mode,
                                                 const string &app_id) noexcept {
    // 2023/03/14 测试环境下保持成功解析字段的信息
    string debug_parsed_str;

    // @2019/08/28 初始化uid的值
    result.uid        = 0;
    result.uid64      = 0;
    string colNameDes = "";
    // 通过uri判断该事件是否需要对uid字段进行改造
    bool need_modify_uid = (result.Uri == LIKE_COMMON_URI || result.Uri == xxx_SERVER_URI) ? true : false;

    // added @2023/10/27 by meng: 复用uri的判断.
    bool b_multiplexd_uri = false;
    xxx::pb3::MultiplexEvent multiplex_event;
    if (MySingleton<global::Global>::instance().GetMultiplexEvent(result.Uri, &multiplex_event)) {
        b_multiplexd_uri = true;
    }

    try {
        stringstream strhead, strtail;
        bool head_complete = false;

        // added @2023/10/27 by meng: 复用uri的处理.
        string _app_id = app_id;
        if (b_multiplexd_uri && !Is_Http) {
            // TCP事件：采用事件定义的app_id
            _app_id = std::to_string(multiplex_event.app_id());
        }
        if (!Is_Http && Is_Event_Tcp_Topic_Add_Appid) {
            result.Topic += "_" + _app_id;
            result.AppId = _app_id;
        } else if (!Is_Http) {
            result.AppId = _app_id;
        }

        // 上个字段是否uid字段
        bool b_last_field_is_uid = false;
        // 遍历每个字段
        for (columnlist_t::iterator itor = Columnlist.begin(); itor != Columnlist.end(); itor++) {
            colNameDes = itor->Name;
            if (up.size() == 0) {
                break;
            }

            bool isFirst = false;
            if (itor == Columnlist.begin()) isFirst = true;

            ColumnConfigElem &elem = *itor;
            // yy_to_pb: 在逐个解析yy格式字段的同时，也将字段信息存储到结果缓存对象ResultCache的字段列表column_list。
            YYColumnConfigElem *p_yy_elem = nullptr;
            if (need_convert_pb) {
                size_t pb_idx = static_cast<int>(itor - Columnlist.begin());
                // 在动态关闭事件的yy-to-pb功能时，会出现result.column_list为空的情况！
                if (pb_idx < result.column_list.size()) {
                    p_yy_elem = &(result.column_list[pb_idx]);
                }
            }
            if (elem.SubList.size() > 0) {  // 当前字段是vector<struct>类型
                result.SubName    = elem.Name;
                result.IsSeparate = elem.IsSeparate;
                if (!ExtractSubColumns(up, elem, result, colNameDes, need_modify_uid, &debug_parsed_str, p_yy_elem))
                    return false;
                head_complete = true;
            } else {
                stringstream &strtmp = head_complete ? strtail : strhead;
                if (!isFirst && !b_last_field_is_uid) strtmp << ",";
                if (need_modify_uid && elem.is_uid_field) {  // 本字段是uid字段
                    b_last_field_is_uid = true;
                } else {
                    b_last_field_is_uid = false;
                }
                ExtractFieldRt exrt;
                // 注意：`result.uid64`的判断当前比较啰嗦 没有传入！
                if (!ExtractField(up, elem, elem.Is_Appflag_column, elem.is_uid_field, strtmp, exrt, need_modify_uid,
                                  atoi(result.AppId.c_str()), result.uid, &debug_parsed_str, p_yy_elem)) {
                    return false;
                }
                // 解析到的uid值
                if (0 != exrt.uid) {
                    result.uid = exrt.uid;
                }
                if (Is_Http && !exrt.AppId.empty()) {
                    if (elem.Suffix_Values.count(exrt.AppId) > 0) result.Topic += "_" + exrt.AppId;
                    result.AppId = exrt.AppId;

                    // added @2023/10/27 by meng: 复用uri的处理.
                    if (b_multiplexd_uri) {
                        // HTTP事件: 非法复用app_id的判断.
                        if (0 == elem.Suffix_Values.count(exrt.AppId)) {
                            // 非法复用的app_id报上来, 还是采用事件所属的app_id.
                            result.AppId = std::to_string(multiplex_event.app_id());
                            // Topic还是跟修改前的非法复用规则一致，即没有app_id后缀：否则现存的Kafka入库就受影响了。
                        }
                    }
                }
                if (0 != exrt.uid64) {
                    result.uid64 = exrt.uid64;
                }
                // @2020/06/24: 指定为1才能打开开关.
                if (1 == exrt.uid_switch) {
                    result.b_uid_switch = true;
                }
            }
        }

        if (need_modify_uid) {
            strtail << ",";
            // 若uid和uid64字段的值相等或uid64的值为0时，不做变动.
            // @2020/06/23 新增一个条件: 当uid替换开关没有显示设置时, 也不做变动!
            if (!(result.b_uid_switch) || static_cast<uint64_t>(result.uid) == result.uid64 || 0 == result.uid64) {
                strtail << "\"" << UID_FIELD_NAME << "\":" << result.uid;
            } else {  // 若uid和uid64字段的值不相等，uid字段写入uid64字段的值.
                strtail << "\"" << UID_FIELD_NAME << "\":" << result.uid64;
            }
        }

        // pb to string
        if (need_convert_pb) {
            YYSerializeToString(&result);
        }

        result.Header = strhead.str();
        result.Tail   = strtail.str();

        if (Is_Filter_Common_Subevent && Is_Common && !Sub_EventID_list) {
            result.isAllFilter = true;
        } else if (Is_Common && Sub_EventID_list) {
            subEventAppIdMap_t::iterator map_itor = Sub_EventID_list->end();
            if (!result.AppId.empty()) map_itor = Sub_EventID_list->find(result.AppId);
            if (map_itor == Sub_EventID_list->end()) {  // 未找到appi对应的通用配置，为新增的app数据
                LOG(WARNING) << "filter, cann't find app event common config, appId:" << result.AppId
                             << ", topic:" << result.Topic.c_str();
                result.isAllFilter = true;
                return true;
            }

            // 进行事件过滤操作
            if (Is_Filter_Common_Subevent) {
                bool isAllfilter = true;
                for (vector<SubColumnResult>::iterator itor = result.Subs.begin(); itor != result.Subs.end(); itor++) {
                    // 属于黑名单事件直接过滤
                    if (map_itor->second->black_record_set.count(itor->FlagId) > 0) {
                        itor->isFilter = true;
                        if (is_test_mode)
                            LOG(WARNING) << "black filter, appId:" << result.AppId << ", flagId:" << itor->FlagId;
                    } else if ((map_itor->second->is_filter == 1 || is_test_mode) &&
                               map_itor->second->event_filter_set.count(itor->FlagId) == 0) {
                        // 事件打点关联配置cfg_event_common_relate_new表对应is_filter为1，或者是测试模式
                        // 则按照白名单的方式进行过滤
                        itor->isFilter = true;
                        LOG(WARNING) << "filter, appId:" << result.AppId << ", flagId:" << itor->FlagId;
                    } else {
                        itor->isFilter = false;
                        isAllfilter    = false;
                    }
                }
                result.isAllFilter = isAllfilter;
            }

            for (vector<SubColumnResult>::iterator itor = result.Subs.begin(); itor != result.Subs.end(); itor++) {
                if (itor->isSendKafka) result.needSendKafka = true;
                if (map_itor->second->alone_record_set.count(itor->FlagId) > 0) {
                    itor->isAloneRecord        = true;
                    result.needSendAloneRecord = true;
                }
                if (map_itor->second->send_new_kafka_set.count(itor->FlagId) > 0) {
                    itor->isSendNewKafka    = true;
                    result.needSendNewKafka = true;
                }
                // 判断是否按uid分区(kafka)
                if (map_itor->second->uid_partition_set.count(itor->FlagId) > 0) {
                    itor->is_uid_partition  = true;
                    result.is_uid_partition = true;
                }
                if (map_itor->second->one_copy_alone_set.count(itor->FlagId) > 0) {
                    itor->is_one_copy_alone  = true;
                    result.is_one_copy_alone = true;
                }

                if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
                    itor->isAloneRecord        = true;
                    result.needSendAloneRecord = true;

                    itor->is_one_copy_alone  = true;
                    result.is_one_copy_alone = true;
                }
            }
        }
    } catch (UnpackError &e) {
        LOG(WARNING) << "unpack failed, uri:" << result.Uri << ", col:" << colNameDes << ", msg:" << e.what();
        // 测试环境
        if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
            string info = fmt::format("{}=> {} <= unpack failed!", debug_parsed_str, colNameDes);
            MySingleton<debug_log::LogManager>::instance().PushFailDebug(Uri, Event_Name, atoi(app_id.c_str()), info);
        }
        return false;
    }
    return true;
}

void EventConfigElem::ExtractResultCacheToJSON(ResultCache &result, vector<std::shared_ptr<WalItem>> *p_send_logs) {
    if (result.IsSeparate) {
        // 分拆模式，将结构体数组拆成多条记录
        if (p_send_logs) {
            vector<SubColumnResult>::iterator itor = result.Subs.begin();
            for (; itor != result.Subs.end(); itor++) {
                SubColumnResult &sub = *itor;
                if (sub.isFilter) continue;

                stringstream strline;
                strline << "{\"rip\":\"" << result.Ip << "\",\"rtime\":\"" << timestamptodate(result.Timestamp)
                        << "\",\"rchannel\":\"" << result.rchannel << "\",\"be_time\":" << result.backend_timestamp
                        << ",\"be_ip\":\"" << result.backend_ip << "\",";

                if (!result.Header.empty())
                    strline << result.Header << "," << sub.SubResult << result.Tail << "}";
                else
                    strline << sub.SubResult << result.Tail << "}";

                // @2020/10/28: 当前还是存在历史分拆模式过来的数据, 所以还得随机过滤.
                if (!(::xxx::Singleton<FilterLog>::get()->JudgeFilter(atoi(result.AppId.c_str()), result.Topic,
                                                                       result.region))) {
                    std::shared_ptr<WalItem> wal_input = std::make_shared<WalItem>();
                    KafkaFormatHelper::buildWalPkg(result.Uri, result.event_name, result.Topic, result.Timestamp,
                                                   strline.str(), result.AppId, wal_input);
                    p_send_logs->push_back(wal_input);
                }
            }
        }
    } else {
        // 普通模式，一个请求生成一条记录
        // @2020/07/01: 随机过滤
        if (p_send_logs && !(::xxx::Singleton<FilterLog>::get()->JudgeFilter(atoi(result.AppId.c_str()), result.Topic,
                                                                              result.region))) {
            bool b_subs_empty = false;
            string line       = ExtractUnitToJSON(result, result.Subs, false, true, &b_subs_empty);
            // @2020/10/13: 稳妥起见, 只有三大App通用上报母topic的events数组为空时才过滤.
            // 因为三大App通用上报的数据由flink消费, 而flink在遇到events数组为空时就丢弃了.
            // 所以在xxx过滤能减少kafka的入流量且不影响HDFS入库的数据量.
            // 269057: xxxLive的HTTP通用上报事件URI
            // 515270: xxxLive的TCP通用上报事件URI
            // 512001: Likee的HTTP通用上报事件URI
            // 259270: Likee的TCP通用上报事件URI
            // 781057: Indigo的HTTP通用上报事件URI
            // 515526: Indigo的TCP通用上报事件URI
            if (!(b_subs_empty && (269057 == result.Uri || 515270 == result.Uri || 512001 == result.Uri ||
                                   259270 == result.Uri || 781057 == result.Uri || 515526 == result.Uri))) {
                std::shared_ptr<WalItem> wal_input = std::make_shared<WalItem>();
                // 按kafkaChannel格式进行序列化
                KafkaFormatHelper::buildWalPkg(result.Uri, result.event_name, result.Topic, result.Timestamp, line,
                                               result.AppId, wal_input);
                p_send_logs->push_back(wal_input);
            }
        }

        // 通用打点子事件分拆topic，如like_user_event_0201001
        if (result.needSendAloneRecord && p_send_logs) {
            map<string, vector<SubColumnResult> *> subs_out;
            // 按通用打点事件进行归类，每一个事件组成一条记录
            ClassficattionAloneRecByFlagId(result.Subs, subs_out);
            for (map<string, vector<SubColumnResult> *>::iterator itor = subs_out.begin(); itor != subs_out.end();
                 itor++) {
                vector<SubColumnResult> *aloneRecs = itor->second;
                string suffix                      = "_" + itor->first;
                // @2020/07/01: 随机过滤
                if (::xxx::Singleton<FilterLog>::get()->JudgeFilter(atoi(result.AppId.c_str()), result.Topic + suffix,
                                                                     result.region)) {
                    delete aloneRecs;
                    continue;
                }
                string sub_line                        = ExtractUnitToJSON(result, *aloneRecs, false, false, nullptr);
                std::shared_ptr<WalItem> sub_wal_input = std::make_shared<WalItem>();
                KafkaFormatHelper::buildWalPkg(result.Uri, result.event_name, result.Topic + suffix, result.Timestamp,
                                               sub_line, result.AppId, sub_wal_input);
                p_send_logs->push_back(sub_wal_input);
                delete aloneRecs;
            }
        }
    }
}
////////////////////////////////////////////////////////////////////////////////
void EventConfigElem::InitYYColumnConfigElem(std::vector<YYColumnConfigElem> *p_column_list) noexcept {
    for (const auto &item : Columnlist) {
        YYColumnConfigElem elem;
        elem.name_        = item.Name;
        elem.type_        = item.Type;
        elem.is_unsigned_ = item.IsUnsigned;
        if (!item.SubList.empty()) {  // vector<struct>
            vector<YYSubColumnConfigElem> sub_elem_list;
            for (const auto &sub_item : item.SubList) {
                YYSubColumnConfigElem sub_elem;
                sub_elem.name_        = sub_item.Name;
                sub_elem.type_        = sub_item.Type;
                sub_elem.is_unsigned_ = sub_item.IsUnsigned;
                sub_elem_list.push_back(sub_elem);
            }
            // 在初始化時暂时只初始化子字段數組的第一個元素
            elem.sub_list_.push_back(sub_elem_list);
        }
        p_column_list->push_back(elem);
    }
}

void EventConfigElem::YYSerializeToString(ResultCache *p_result) noexcept {
    ProtoContentBuilder pb_builder;
    // 如果需要转化为PB对protobuilder类初始化
    bool bret = pb_builder.Init(p_result->event_id);
    if (!bret) {
        need_convert_pb           = false;
        p_result->need_convert_pb = false;
        return;
    }

    // 遍历事件的每个字段
    for (const auto &column_elem : p_result->column_list) {
        SubConvertInfo info;
        // vector<struct>字段
        if (!column_elem.sub_list_.empty()) {
            pb_builder.SetRepeatedField(column_elem);
        } else {  // 普通字段
            pb_builder.SetNorField(column_elem);
        }
    }

    // pb序列化为string
    pb_builder.SerializeToString(&(p_result->pb_payload));
}
////////////////////////////////////////////////////////////////////////////////
string EventConfigElem::ExtractUnitToJSON(ResultCache &result, vector<SubColumnResult> &subs, bool new_kafka,
                                          bool need_send_alone, bool *p_subs_empty) {
    stringstream strline;
    strline << "{\"rip\":\"" << result.Ip << "\",\"rtime\":\"" << timestamptodate(result.Timestamp)
            << "\",\"rchannel\":\"" << result.rchannel << "\",\"be_time\":" << result.backend_timestamp
            << ",\"be_ip\":\"" << result.backend_ip << "\",";

    if (!result.Header.empty()) strline << result.Header;
    if (p_subs_empty) {
        *p_subs_empty = true;
    }
    if (subs.size() > 0) {
        if (!result.Header.empty()) strline << ",";
        strline << "\"" << result.SubName << "\":[";
        vector<SubColumnResult>::iterator itor = subs.begin();
        for (int j = 0; itor != subs.end(); itor++) {
            SubColumnResult &sub = *itor;
            if (sub.isFilter || (new_kafka && !sub.isSendNewKafka) ||
                (need_send_alone && sub.isAloneRecord && sub.is_one_copy_alone)) {
                continue;
            }

            if (j != 0) strline << ",";
            strline << "{" << sub.SubResult << "}";
            j++;
            if (p_subs_empty) {
                *p_subs_empty = false;  // 表明至少有一个event_id存在
            }
        }
        strline << "]";
    }
    strline << result.Tail << "}";
    return strline.str();
}

void EventConfigElem::ClassficattionAloneRecByFlagId(vector<SubColumnResult> &subs_in,
                                                     map<string, vector<SubColumnResult> *> &subs_out) {
    for (vector<SubColumnResult>::iterator itor = subs_in.begin(); itor != subs_in.end(); itor++) {
        if (!itor->isAloneRecord) continue;
        if (subs_out.find(itor->FlagId) == subs_out.end())
            subs_out.insert(make_pair(itor->FlagId, new vector<SubColumnResult>));
        subs_out[itor->FlagId]->push_back(*itor);
    }
}

bool EventConfigElem::ExtractSubColumns(const Unpack &up, ColumnConfigElem &elem, ResultCache &result,
                                        string &colNameDes, bool need_modify_uid, string *p_parsed_str,
                                        YYColumnConfigElem *p_yy_elem) {
    uint32_t count = up.pop_uint32();
    uint32_t num   = count;
    if (count > MAX_VECTOR_STRUCT_SIZE) {
        LOG(WARNING) << "pack uri:" << result.Uri << " vector struct size exceed max limit, size:" << count;
        // 测试环境
        if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
            string info = fmt::format("{}=> {} <= vector struct size={} exceed max limit={}!", *p_parsed_str, elem.Name,
                                      count, MAX_VECTOR_STRUCT_SIZE);
            MySingleton<debug_log::LogManager>::instance().PushFailDebug(Uri, Event_Name, atoi(app_id.c_str()), info);
        }
        return false;
    }

    // 不是所有的事件都需要yy-to-pb
    if (p_yy_elem) {
        // sub_list_(vector类型)当前只保存了一个元素(struct内字段),
        // 需要扩充sub_list_以便使其大小达到请求传过来的数组大小.
        while (num > 1) {
            p_yy_elem->sub_list_.push_back((p_yy_elem->sub_list_)[0]);
            num--;
        }
        num = count;
    }

    // 遍历vector的每个元素
    for (; num > 0; --num) {
        if (up.size() == 0) {
            LOG(WARNING) << "pack uri:" << result.Uri << " has no data when unpack elem name:" << elem.Name
                         << ", type:" << elem.StrType;
            break;
        }
        stringstream strsub;
        SubColumnResult subResult;
        // 遍历struct内每个字段
        for (subcolumnlist_t::iterator itor = elem.SubList.begin(); itor != elem.SubList.end(); itor++) {
            colNameDes = itor->Name;
            if (up.size() == 0) {
                LOG(WARNING) << "pack uri:" << result.Uri << " has no data when unpack sub elem name:" << itor->Name
                             << ", type:" << itor->StrType;
                break;
            }
            if (itor != elem.SubList.begin()) strsub << ",";
            SubColumnConfigElem &subelem = *itor;
            // yy_to_pb: 在逐个解析yy格式字段的同时，也将字段信息存储到结果缓存对象ResultCache的字段列表column_list。
            YYSubColumnConfigElem *p_yy_subelem = nullptr;
            if (p_yy_elem) {
                // 在动态关闭事件的yy-to-pb功能时，会出现result.column_list为空的情况！
                size_t pb_idx = static_cast<int>(itor - elem.SubList.begin());
                if (pb_idx < (p_yy_elem->sub_list_)[num - 1].size()) {
                    // num - 1 表示当前vector元素的下标
                    p_yy_subelem = &((p_yy_elem->sub_list_)[num - 1][pb_idx]);
                }
            }
            ExtractFieldRt exrt;
            // 注意：`result.uid64`的判断当前比较啰嗦 没有传入！
            if (!ExtractField(up, subelem, false, false, strsub, exrt, need_modify_uid, atoi(result.AppId.c_str()),
                              result.uid, p_parsed_str, p_yy_subelem)) {
                return false;
            }
            if (!exrt.FlagId.empty()) subResult.FlagId = exrt.FlagId;
            if (exrt.NeedSendKafka) subResult.isSendKafka = true;
        }
        subResult.SubResult = strsub.str();
        result.Subs.push_back(subResult);
    }
    return true;
}

EventConfigManager::EventConfigManager()
    : m_mapConfig(NULL)
    , m_subEventSet(NULL)
    , m_last_modify(0)
    , m_subevent_last_modify(-1)
    , m_appid_last_modify(0)
    , m_ip2region_last_modify(-1)
    , topic_appid_last_modify_(0)
    , filter_log_last_modify_(0)
    , m_is_http(true)
    , m_is_test_mode(false)
    , m_is_filter_common_subevent(true)
    , m_ip2region(NULL)
    , m_mutil_topic_mapping_cluster_table("")
    , conversion_event_last_ts_(0)
    , pb_event_last_ts_(0) {
    pthread_rwlock_init(&m_rwlock, NULL);
    pthread_rwlock_init(&m_region_rwlock, NULL);
}

EventConfigManager::~EventConfigManager() {
    if (m_mapConfig) {
        for (evUri2Config_t::iterator itor = m_mapConfig->begin(); itor != m_mapConfig->end(); itor++) {
            EventConfigElem *elem = itor->second;
            delete elem;
        }
        delete m_mapConfig;
    }

    if (m_subEventSet) {
        for (subEventSet_t::iterator itor = m_subEventSet->begin(); itor != m_subEventSet->end(); itor++) {
            subEventAppIdMap_t *mapsubs = itor->second;
            for (subEventAppIdMap_t::iterator map_itor = mapsubs->begin(); map_itor != mapsubs->end(); map_itor++) {
                event_info_set *subs = map_itor->second;
                delete subs;
            }
            delete mapsubs;
        }
        delete m_subEventSet;
    }

    if (DBBillCenter) {
        delete DBBillCenter;
        DBBillCenter = NULL;
    }

    pthread_rwlock_destroy(&m_rwlock);
    pthread_rwlock_destroy(&m_region_rwlock);
}

bool EventConfigManager::Init(xxxHttpBackendConf *server_config) {
    p_server_config                     = server_config;
    m_is_http                           = server_config->service_conf().is_http();
    m_is_test_mode                      = server_config->service_conf().is_test_mode();
    m_topic_appid_suffix                = server_config->service_conf().topic_appid_suffix();
    m_is_filter_common_subevent         = server_config->service_conf().is_filter_common_subevent();
    m_ip2region_file_path               = server_config->service_conf().ip2region_file_path();
    m_mutil_topic_mapping_cluster_table = server_config->mutil_region_conf().mutil_topic_mapping_cluster_table();
    DBBillCenter                        = new DBOperator;
    ostringstream os_url;
    os_url << "tcp://" << server_config->event_db_conf().db_host() << ":" << server_config->event_db_conf().db_port();
    DBBillCenter->dbop_set_config(os_url.str().c_str(), server_config->event_db_conf().db_user().c_str(),
                                  server_config->event_db_conf().db_passwd().c_str(),
                                  server_config->event_db_conf().db_name().c_str());

    m_mapConfig   = new evUri2Config_t;
    m_subEventSet = new subEventSet_t;
    m_appIdMap    = new appIdMap_t;
    if (!load(true)) {
        return false;
    }
    return true;
}

bool EventConfigManager::Updateload() {
    LOG(INFO) << "updating load event config...";
    bool result = true;
    if (!load(false)) {
        LOG(WARNING) << "update event config failed.";
        result = false;
    }
    LOG(INFO) << "update load event config done";
    return result;
}

EventConfigElem *EventConfigManager::GetEventConfigElem(URI_TYPE uri) {
    if (!m_mapConfig) return NULL;
    // pthread_mutex_lock(&m_mutex);
    pthread_rwlock_rdlock(&m_rwlock);
    evUri2Config_t::iterator itor = m_mapConfig->find(uri);
    if (itor != m_mapConfig->end()) {
        // m_is_lock = true;
        // pthread_mutex_unlock(&m_mutex);
        // pthread_rwlock_unlock(&m_rwlock);
        return itor->second;
    }
    // pthread_mutex_unlock(&m_mutex);
    pthread_rwlock_unlock(&m_rwlock);
    return NULL;
}

void EventConfigManager::ReleaseEventConfigElem() {
    /*pthread_mutex_lock(&m_mutex);
    m_is_lock = false;
    pthread_cond_signal(&m_cond);
    pthread_mutex_unlock(&m_mutex);*/
    pthread_rwlock_unlock(&m_rwlock);
}

bool EventConfigManager::IfAppIdValid(int app_id) {
    appIdMap_t::iterator itor = m_appIdMap->find(app_id);
    if (itor != m_appIdMap->end()) {
        return true;
    }
    return false;
}

std::string EventConfigManager::GetAppNameFromId(int app_id) {
    appIdMap_t::iterator itor = m_appIdMap->find(app_id);
    if (itor != m_appIdMap->end()) {
        return itor->second;
    }
    return "";
}

std::string EventConfigManager::Ip2region(const string &ip) {
    try {
        if (ip == "") {
            LOG(INFO) << "ip empty, set default HK";
            return "香港";
        }
        if (!m_ip2region) {
            LOG(INFO) << "ip2region point NULL, set default HK";
            return "香港";
        }
        std::vector<std::string> ipInfo = m_ip2region->Find(ip, "CN");
        if (ipInfo.size()) {
            return ipInfo[0];
        } else {
            LOG(INFO) << "ip:" << ip << " not found, set default HK";
            return "香港";
        }
    } catch (const char *e) {
        // log(Info, "Find throw error:%s, set default HK", e);
        return "香港";
    }
}

void EventConfigManager::updateEventConfig(EventConfigElem *elem) {
    /*pthread_mutex_lock(&m_mutex);
    while(m_is_lock)
    {
        pthread_cond_wait(&m_cond, &m_mutex);
    }*/

    pthread_rwlock_wrlock(&m_rwlock);
    evUri2Config_t::iterator itor = m_mapConfig->find(elem->Uri);
    if (itor != m_mapConfig->end()) {
        EventConfigElem *oldelem = itor->second;
        LOG(INFO) << "delete old event config, event_name:" << oldelem->Event_Name;
        delete oldelem;
    }
    (*m_mapConfig)[elem->Uri] = elem;
    if (m_subEventSet && m_subEventSet->find(elem->Uri) != m_subEventSet->end()) {
        elem->Sub_EventID_list = (*m_subEventSet)[elem->Uri];
        LOG(INFO) << "assgin sub event set for event_name:" << elem->Event_Name;
    }
    LOG(INFO) << "add new event config, event_name:" << elem->Event_Name;
    // pthread_mutex_unlock(&m_mutex);
    pthread_rwlock_unlock(&m_rwlock);
}

void EventConfigManager::updateSubEventSet(subEventSet_t &subs) {
    pthread_rwlock_wrlock(&m_rwlock);
    for (subEventSet_t::iterator itor = subs.begin(); itor != subs.end(); itor++) {
        subEventSet_t::iterator sub_itor = m_subEventSet->find(itor->first);
        if (sub_itor == m_subEventSet->end()) {
            m_subEventSet->insert(make_pair(itor->first, itor->second));
        } else {
            subEventAppIdMap_t *submapset = sub_itor->second;
            for (subEventAppIdMap_t::iterator app_itor = submapset->begin(); app_itor != submapset->end(); app_itor++) {
                event_info_set *subset = app_itor->second;
                delete subset;
            }
            delete submapset;
            sub_itor->second = itor->second;
        }
        evUri2Config_t::iterator ev_itor = m_mapConfig->find(itor->first);
        if (ev_itor != m_mapConfig->end()) {
            ev_itor->second->Sub_EventID_list = itor->second;
            LOG(INFO) << "reload sub event set for event_name:" << ev_itor->second->Event_Name;
        }
    }
    pthread_rwlock_unlock(&m_rwlock);
}

void EventConfigManager::updateAppIdMap(const appIdMap_t &apps) {
    pthread_rwlock_wrlock(&m_rwlock);
    for (appIdMap_t::const_iterator itor = apps.begin(); itor != apps.end(); itor++) {
        m_appIdMap->insert(std::make_pair(itor->first, itor->second));
    }
    pthread_rwlock_unlock(&m_rwlock);
}

bool EventConfigManager::ip2region_file_change(const string &path, const time_t &ip2region_last_modify_saved,
                                               time_t *ip2region_last_modify) {
    bool result = false;
    struct stat buf;
    stat(path.c_str(), &buf);
    *ip2region_last_modify = buf.st_mtime;
    if (ip2region_last_modify_saved != *ip2region_last_modify) {
        result = true;
    }
    return result;
}

void EventConfigManager::updateIp2region(const string &path) {
    pthread_rwlock_wrlock(&m_region_rwlock);
    // 判断文件是否存在
    if (access(path.c_str(), F_OK) == -1) {
        LOG(ERROR) << "path:" << path << " file not found.";
        pthread_rwlock_unlock(&m_region_rwlock);
        return;
    }
    std::shared_ptr<ipdb::City> ip2region = NULL;
    try {
        ip2region = std::make_shared<ipdb::City>(path);
    } catch (const char *e) {
        LOG(ERROR) << "path:" << path << " file size wrong.";
        pthread_rwlock_unlock(&m_region_rwlock);
        return;
    }
    m_ip2region = ip2region;
    pthread_rwlock_unlock(&m_region_rwlock);
}

bool EventConfigManager::load(bool b_first) {
    string time_field = "audit_time";
    if (m_is_test_mode) time_field = "update_time";

    if (DBOP_FAIL == DBBillCenter->dbop_connect()) {
        LOG(ERROR) << "connect mysql failed.";
        return false;
    }

    evSummarylist_t newcfgs;
    int ret = DBBillCenter->dbop_get_new_events(time_field, m_last_modify, m_is_http, newcfgs);
    if (ret == DBOP_FAIL) {
        LOG(ERROR) << "can't get new events, time_field:" << time_field << ", last_modify:" << m_last_modify
                   << ", is_http:" << (m_is_http ? "true" : "false");
        DBBillCenter->dbop_shutdown();
        return false;
    }

    if (newcfgs.size() > 0) {
        LOG(INFO) << "get new events, count:" << newcfgs.size() << ", start to reload.";
    }

    for (evSummarylist_t::iterator itor = newcfgs.begin(); itor != newcfgs.end(); itor++) {
        EventSummary &summary = *itor;
        // if(!loadEvent(summary.Event_Id, summary.Event_Name, summary.Uri,
        // summary.Topic, summary.topic_suffix_key,
        // summary.topic_suffix_values))
        if (!loadEvent(summary)) {
            LOG(ERROR) << "load event failed, event_name:" << summary.Event_Name << ", event_id:" << summary.Event_Id
                       << ", uri:" << summary.Uri << ", topic:" << summary.Topic;
            DBBillCenter->dbop_shutdown();
            return false;
        }
        m_last_modify = summary.Last_Modify;
    }

    time_t subevent_last_modify;
    if (DBBillCenter->dbop_common_subevent_change(m_subevent_last_modify, subevent_last_modify)) {
        LOG(INFO) << "common subevent has change, start to reload";
        subEventSet_t subs;
        if (DBBillCenter->dbop_get_common_subevents(subs, m_is_http) == DBOP_SUCC) {
            updateSubEventSet(subs);
            m_subevent_last_modify = subevent_last_modify;
        }
    }

    time_t appid_last_modify;
    if (DBBillCenter->dbop_appid_change(m_appid_last_modify, &appid_last_modify)) {
        LOG(INFO) << "appid set has change, start to update";
        appIdMap_t apps;
        if (DBBillCenter->dbop_get_appid(&apps, m_appid_last_modify) == DBOP_SUCC) {
            updateAppIdMap(apps);
            m_appid_last_modify = appid_last_modify;
        }
    }

    // 获取ip2region文件更新信息
    time_t ip2region_last_modify;
    if (ip2region_file_change(m_ip2region_file_path, m_ip2region_last_modify, &ip2region_last_modify)) {
        LOG(INFO) << "ip2region file has change, start to reload";
        updateIp2region(m_ip2region_file_path);
        m_ip2region_last_modify = ip2region_last_modify;
    }

    // 获取新增的切换topic列表
    bool b_topic_addpid_first_loaded = false;
    if (::xxx::Singleton<TopicAppidDBuf>::get()->IsEnable()) {
        vector<TopicAppidDBuf::TopicInfo> vec;
        ret = DBBillCenter->NewSwitchTopics(&topic_appid_last_modify_, &vec, m_mutil_topic_mapping_cluster_table);
        if (ret == DBOP_FAIL) {
            LOG(ERROR) << "NewSwitchTopics! last_modify:" << topic_appid_last_modify_;
            DBBillCenter->dbop_shutdown();
            return false;
        }
        if (!vec.empty()) {
            LOG(INFO) << "NewSwitchTopics count:" << vec.size() << ", start to reload.";
            if (b_first) {
                ::xxx::Singleton<TopicAppidDBuf>::get()->Init(vec);
                b_topic_addpid_first_loaded = true;
            } else {
                ::xxx::Singleton<TopicAppidDBuf>::get()->Write(vec);
            }
        }
    }
    // fixed @2023/07/04: 加载手动配置项 应该不受配置开关的限制，因为在测试环境下开关处于关闭的状态。
    {
        vector<TopicAppidDBuf::TopicInfo> vec;

        // 每次更新都加载手动配置项，以便覆盖数据库配置。
        for (int i = 0; i < p_server_config->manual_conf().topic_switch_size(); i++) {
            TopicAppidDBuf::TopicInfo topic_info;
            topic_info.topic = p_server_config->manual_conf().topic_switch(i).topic();
            vector<string> tmp_values;
            str_split_by_char(p_server_config->manual_conf().topic_switch(i).cluster_list().c_str(), '|', tmp_values);
            for (const auto &s : tmp_values) {
                topic_info.cluster_id_set.insert(atoi(s.c_str()));
            }
            topic_info.status = p_server_config->manual_conf().topic_switch(i).status();
            vec.push_back(topic_info);

            LOG(INFO) << "Manual config topic switch, topic: " << topic_info.topic
                      << ", cluster_id: " << p_server_config->manual_conf().topic_switch(i).cluster_list().c_str();
        }
        if (!vec.empty()) {
            LOG(INFO) << "Manual-NewSwitchTopics count:" << vec.size() << ", start to reload.";
            if (b_first && !b_topic_addpid_first_loaded) {
                ::xxx::Singleton<TopicAppidDBuf>::get()->Init(vec);
            } else {
                ::xxx::Singleton<TopicAppidDBuf>::get()->Write(vec);
            }
        }
    }

    // 获取新的过滤信息
    if (::xxx::Singleton<FilterLog>::get()->IsEnable()) {
        vector<FilterLog::FilterInfo> vec;
        ret = DBBillCenter->NewFilterLogs(&filter_log_last_modify_, &vec);
        if (ret == DBOP_FAIL) {
            LOG(ERROR) << "NewFilterLogs failed! last_modify:" << filter_log_last_modify_;
            DBBillCenter->dbop_shutdown();
            return false;
        }
        if (!vec.empty()) {
            LOG(INFO) << "NewFilterLogs count:" << vec.size() << ", start to reload.";
            if (b_first) {
                ::xxx::Singleton<FilterLog>::get()->Init(vec);
            } else {
                ::xxx::Singleton<FilterLog>::get()->Write(vec);
            }
        }
    }

    // 获取入口处随机丢弃比例
    if (xxx::Singleton<EntranceRandomDiscard>::get()->Switch()) {
        uint32_t value;
        if (DBBillCenter->EntranceDiscardRatio(&value)) {
            LOG(INFO) << "EntranceRandomDiscard: ratio=" << value;
            xxx::Singleton<EntranceRandomDiscard>::get()->SetRatio(value);
        }
    }

    // 获取app_id和app_name的对应关系
    {
        vector<AppidNameMapping::MappingItem> vec;
        ret = DBBillCenter->GetAppidName(&vec);
        if (ret == DBOP_FAIL) {
            LOG(ERROR) << "GetAppidName failed!";
            DBBillCenter->dbop_shutdown();
            return false;
        }
        if (!vec.empty()) {
            LOG(INFO) << "GetAppidName, start to reload.";
            if (b_first) {
                ::xxx::Singleton<AppidNameMapping>::get()->Init(vec);
            } else {
                ::xxx::Singleton<AppidNameMapping>::get()->Write(vec);
            }
        }
    }

    // 获取新增YY转PB事件
    if (xxx::Singleton<conversion_event::ConversionEvent>::get()->IsEnable()) {
        std::vector<conversion_event::EventInfo> vec;
        mysql_.NewConversionEvents(&vec, &conversion_event_last_ts_, &pb_event_last_ts_);
        if (!vec.empty()) {
            LOG(INFO) << "NewConversionEvents count:" << vec.size() << ", start to reload.";
            if (b_first) {
                xxx::Singleton<conversion_event::ConversionEvent>::get()->Init(vec);
            } else {
                xxx::Singleton<conversion_event::ConversionEvent>::get()->Write(vec);
            }
        }
    }

    DBBillCenter->dbop_shutdown();

    return true;
}

bool EventConfigManager::loadEvent(const EventSummary &summary) {
    // EventConfigElem *elem = new EventConfigElem(summary.Event_Name,
    // summary.Uri, summary.Topic, summary.topic_suffix_key,
    //        summary.topic_suffix_values, summary.Is_Common,
    //        m_is_filter_common_subevent);
    EventConfigElem *elem = new EventConfigElem(summary, m_topic_appid_suffix, m_is_filter_common_subevent, m_is_http);
    clnSummarylist_t templist;
    if (DBOP_FAIL == DBBillCenter->dbop_get_group_column(summary.Event_Id, templist)) {
        LOG(ERROR) << "get event group column error, event_id:" << summary.Event_Id
                   << ", event_name:" << summary.Event_Name;
        delete elem;
        return false;
    }
    if (!loadColumns(summary.Event_Id, elem, templist, false)) {
        delete elem;
        return false;
    }

    templist.clear();
    if (DBOP_FAIL == DBBillCenter->dbop_get_column(summary.Event_Id, m_is_test_mode, templist)) {
        LOG(ERROR) << "get event column error, event_id:" << summary.Event_Id << ", event_name:" << summary.Event_Name;
        delete elem;
        return false;
    }
    if (!loadColumns(summary.Event_Id, elem, templist, true)) {
        delete elem;
        return false;
    }

    updateEventConfig(elem);

    return true;
}

/*bool EventConfigManager::loadEvent(int event_id, string name, URI_TYPE uri,
string topic, string suffix_key, string suffix_values)
{
    EventConfigElem *elem = new EventConfigElem(name, uri, topic, suffix_key,
suffix_values); clnSummarylist_t templist; if (DBOP_FAIL ==
DBBillCenter->dbop_get_group_column(event_id, templist))
    {
        log(Error, "get event group column error, event_id:%d, event_name:%s",
event_id, name.c_str()); delete elem; return false;
    }
    if (!loadColumns(event_id, elem, templist, false))
    {
        delete elem;
        return false;
    }

    templist.clear();
    if (DBOP_FAIL == DBBillCenter->dbop_get_column(event_id, m_is_test_mode,
templist))
    {
        log(Error, "get event column error, event_id:%d, event_name:%s",
event_id, name.c_str()); delete elem; return false;
    }
    if (!loadColumns(event_id, elem, templist, true))
    {
        delete elem;
        return false;
    }

    updateEventConfig(elem);

    return true;
}*/

bool EventConfigManager::loadColumns(int event_id, EventConfigElem *elem, clnSummarylist_t &clns, bool load_subs) {
    for (clnSummarylist_t::iterator itor = clns.begin(); itor != clns.end(); itor++) {
        ColumnSummary &summary = *itor;
        ColumnConfigElem colConfig;
        colConfig.Name         = summary.Column_Name;
        colConfig.StrType      = summary.Column_Type;
        colConfig.Type         = CTStr2Enum(summary.Column_Type);
        colConfig.IsLongSize   = false;
        colConfig.EncodeBase64 = false;
        if (colConfig.Type == Column_Type_Unkown) {
            LOG(ERROR) << "load event columns error, type element invalid, event:" << elem->Event_Name
                       << ", name:" << summary.Column_Name << ", type:" << summary.Column_Type;
            return false;
        }
        colConfig.IsUnsigned        = true;
        colConfig.IsSeparate        = false;
        colConfig.IsCommonFlag      = false;
        colConfig.Is_Appflag_column = false;
        if (elem->Suffix_Key == summary.Column_Name) {
            colConfig.Is_Appflag_column = true;
            if (!elem->Suffix_values.empty()) {
                vector<string> tmp_values;
                str_split_by_char(elem->Suffix_values.c_str(), '|', tmp_values);
                for (vector<string>::iterator itor = tmp_values.begin(); itor != tmp_values.end(); itor++) {
                    if (colConfig.Suffix_Values.count(*itor) == 0) colConfig.Suffix_Values.insert(*itor);
                }
            }
        }
        // uid 字段的判断
        colConfig.is_uid_field = false;
        if (0 == strcmp(summary.Column_Name.c_str(), UID_FIELD_NAME)) {
            colConfig.is_uid_field = true;
        }
        if (!summary.Column_Ext.empty()) {
            std::map<std::string, std::string> exts;
            str_to_map(summary.Column_Ext.c_str(), '|', ':', exts);
            if (exts.count("isunsigned") > 0) {
                string str_unsigned = exts["isunsigned"];
                if (str_unsigned == "1" || strcasecmp(str_unsigned.c_str(), "true") == 0) {
                    colConfig.IsUnsigned = true;
                } else if (str_unsigned == "0" || strcasecmp(str_unsigned.c_str(), "false") == 0) {
                    colConfig.IsUnsigned = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid isUnsigned value, event:" << elem->Event_Name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
            if (exts.count("separate") > 0) {
                string str_sep = exts["separate"];
                if (str_sep == "1" || strcasecmp(str_sep.c_str(), "true") == 0) {
                    colConfig.IsSeparate = true;
                } else if (str_sep == "0" || strcasecmp(str_sep.c_str(), "false") == 0) {
                    colConfig.IsSeparate = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid separate value, event:" << elem->Event_Name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
            if (exts.count("longsize") > 0) {
                string str_longsize = exts["longsize"];
                if (str_longsize == "1" || strcasecmp(str_longsize.c_str(), "true") == 0) {
                    colConfig.IsLongSize = true;
                } else if (str_longsize == "0" || strcasecmp(str_longsize.c_str(), "false") == 0) {
                    colConfig.IsLongSize = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid longsize value, event:" << elem->Event_Name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
            if (exts.count("encodebase64") > 0) {
                string str_encodebase64 = exts["encodebase64"];
                if (str_encodebase64 == "1" || strcasecmp(str_encodebase64.c_str(), "true") == 0) {
                    colConfig.EncodeBase64 = true;
                } else if (str_encodebase64 == "0" || strcasecmp(str_encodebase64.c_str(), "false") == 0) {
                    colConfig.EncodeBase64 = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid encodebase64 value, event:" << elem->Event_Name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
        }
        if (load_subs && summary.Type_ID == 0) {
            if (!loadSubColumns(event_id, elem->Event_Name, summary.Column_ID, colConfig)) return false;
        }
        elem->Columnlist.push_back(colConfig);
    }

    return true;
}

bool EventConfigManager::loadSubColumns(int event_id, string event_name, int column_id, ColumnConfigElem &colConfig) {
    clnSummarylist_t clns;
    if (DBOP_FAIL == DBBillCenter->dbop_get_subcolumn(event_id, column_id, m_is_test_mode, clns)) {
        LOG(ERROR) << "get event sub column error, event_id:" << event_id << ", event_name:" << event_name
                   << ", column_id:" << column_id;
        return false;
    }

    for (clnSummarylist_t::iterator itor = clns.begin(); itor != clns.end(); itor++) {
        ColumnSummary &summary = *itor;
        SubColumnConfigElem subColumnConfig;
        subColumnConfig.Name         = summary.Column_Name;
        subColumnConfig.StrType      = summary.Column_Type;
        subColumnConfig.Type         = CTStr2Enum(summary.Column_Type);
        subColumnConfig.IsLongSize   = false;
        subColumnConfig.EncodeBase64 = false;
        if (subColumnConfig.Type == Column_Type_Unkown) {
            LOG(ERROR) << "load event sub columns error, type element invalid, event:" << event_name
                       << ", name:" << summary.Column_Name << ", type:" << summary.Column_Type;
            return false;
        }
        subColumnConfig.IsUnsigned   = true;
        subColumnConfig.IsCommonFlag = false;
        if (!summary.Column_Ext.empty()) {
            std::map<std::string, std::string> exts;
            str_to_map(summary.Column_Ext.c_str(), '|', ':', exts);
            if (exts.count("isunsigned") > 0) {
                string str_unsigned = exts["isunsigned"];
                if (str_unsigned == "1" || strcasecmp(str_unsigned.c_str(), "true") == 0) {
                    subColumnConfig.IsUnsigned = true;
                } else if (str_unsigned == "0" || strcasecmp(str_unsigned.c_str(), "false") == 0) {
                    subColumnConfig.IsUnsigned = false;
                } else {
                    LOG(ERROR) << "load event sub columns error, invalid isUnsigned value, event:" << event_name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
            if (exts.count("filters") > 0) {
                string str_filters = exts["filters"];
                std::vector<std::string> filters;
                str_split_by_char(str_filters.c_str(), ',', filters);
                std::vector<std::string>::iterator filter_itor = filters.begin();
                for (; filter_itor != filters.end(); filter_itor++) {
                    std::string filter = *filter_itor;
                    if (filter.empty()) {
                        LOG(ERROR) << "load event sub columns error, invalid filters value, event:" << event_name
                                   << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                        return false;
                    }
                    subColumnConfig.Filters.insert(filter);
                }
            }
            if (exts.count("sendkafka") > 0) {
                string str_sendkafka = exts["sendkafka"];
                std::vector<std::string> sendkafka;
                str_split_by_char(str_sendkafka.c_str(), ',', sendkafka);
                std::vector<std::string>::iterator sendkafka_itor = sendkafka.begin();
                for (; sendkafka_itor != sendkafka.end(); sendkafka_itor++) {
                    std::string sendid = *sendkafka_itor;
                    if (sendid.empty()) {
                        LOG(ERROR) << "load event sub columns error, invalid sendkafka value, event:" << event_name
                                   << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                        return false;
                    }
                    subColumnConfig.SendKafka.insert(sendid);
                }
            }
            /*if (exts.count("sendnewkafka") > 0)
            {
                string str_sendnewkafka = exts["sendnewkafka"];
                std::vector<std::string> sendnewkafka;
                str_split_by_char(str_sendnewkafka.c_str(), ',', sendnewkafka);
                std::vector<std::string>::iterator sendnewkafka_itor =
            sendnewkafka.begin(); for (; sendnewkafka_itor !=
            sendnewkafka.end(); sendnewkafka_itor++)
                {
                    std::string sendnewid = *sendnewkafka_itor;
                    if (sendnewid.empty())
                    {
                        log(Error, "load event sub columns error, invalid
            sendnewkafka value, event:%s, column:%s, ext:%s",
                                event_name.c_str(), summary.Column_Name.c_str(),
            summary.Column_Ext.c_str()); return false;
                    }
                    subColumnConfig.SendNewKafka.insert(sendnewid);
                }
            }*/
            if (exts.count("commonflag") > 0) {
                if (exts["commonflag"] == "1") subColumnConfig.IsCommonFlag = true;
            }
            if (exts.count("longsize") > 0) {
                string str_longsize = exts["longsize"];
                if (str_longsize == "1" || strcasecmp(str_longsize.c_str(), "true") == 0) {
                    subColumnConfig.IsLongSize = true;
                } else if (str_longsize == "0" || strcasecmp(str_longsize.c_str(), "false") == 0) {
                    subColumnConfig.IsLongSize = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid longsize value, event:" << event_name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
            if (exts.count("encodebase64") > 0) {
                string str_encodebase64 = exts["encodebase64"];
                if (str_encodebase64 == "1" || strcasecmp(str_encodebase64.c_str(), "true") == 0) {
                    subColumnConfig.EncodeBase64 = true;
                } else if (str_encodebase64 == "0" || strcasecmp(str_encodebase64.c_str(), "false") == 0) {
                    subColumnConfig.EncodeBase64 = false;
                } else {
                    LOG(ERROR) << "load event columns error, invalid encodebase64 value, event:" << event_name
                               << ", column:" << summary.Column_Name << ", ext:" << summary.Column_Ext;
                    return false;
                }
            }
        }
        colConfig.SubList.push_back(subColumnConfig);
    }
    return true;
}
