// Author: LarryMeng, User, User, User.
#pragma once

#include <string>
#include <ostream>
#include <boost/lexical_cast.hpp>
#include <boost/shared_ptr.hpp>
#include <boost/make_shared.hpp>

#include "encoder/encoder_streamer.h"
#include "encoder/serializer.h"
#include "encoder/writer.h"

#include "global.h"
#include "tools/my_singleton.h"
#include "debug_log/log_manager.h"

#include "logutil.pb.h"
#include "server_config.pb.h"

using namespace xxx::logutil;  // NOLINT

class KafkaFormatHelper {
 public:
    /**
     * @brief 初始化
     *
     * @param `cfg`  配置对象
     *
     * @returns true: 成功
     *         false: 失败
     */
    static bool Init(const xxx::pb3::xxxHttpBackendConf &cfg) { return true; }

    /**
     * @brief 序列化成kafka channel格式
     *
     * @param `uri`        目标事件的标识
     * @param `event_name` 目标事件的名称
     * @param `topic`      发送到kafka的话题
     * @param `nowtime`    当前时间戳
     * @param `msgstr`     数据
     * @param `appid`      记录上报事件的appid, 用于kafka选择发送集群.
     * @param `wal_input`  最终封装的结构体(智能指针)
     */
    static void buildWalPkg(int uri, const string &event_name, const std::string &topic, time_t nowtime,
                            const std::string &msgstr, const std::string &app_id,
                            std::shared_ptr<xxx::logutil::WalItem> &wal_input) {  // NOLINT
        std::string ts = boost::lexical_cast<std::string>(nowtime) + "000";

        // 发送到调试日志
        if (MySingleton<global::Global>::instance().DebugEnvSwitch()) {
            MySingleton<debug_log::LogManager>::instance().PushSuccDebug(uri, event_name, topic, atoi(app_id.c_str()),
                                                                         msgstr);
        }

        std::ostringstream oss;
        encoder::OStringStreamer os(oss);

        encoder::Serializer<encoder::Writer> ss(os);

        ss.writeMapBlock(2);          // 写入Map头，并且包含2个key
        ss.writeString("topic");      // 写入Map的key："topic"
        ss.writeString(topic);        // 写入topic的具体值
        ss.writeString("timestamp");  // 写入Map的key："timestamp"
        ss.writeString(ts);           // 写入timestamp的具体值
        ss.writeMapEnd();             // 写入Map头的尾部

        ss.writeString(msgstr);  // 写入消息体
        wal_input->set_topic(topic);
        wal_input->set_payload(os.getRealStreamer().str());
        wal_input->set_app_id(std::stoi(app_id));
    }

    // 序列化成kafka realtime格式(就是json)
    static void buildWalPkgForContinent(const std::string &topic, const std::string &msgstr,
                                        std::shared_ptr<xxx::logutil::WalItem> &wal_input) {  // NOLINT
        wal_input->set_topic(topic);
        wal_input->set_payload(msgstr);
    }
};
