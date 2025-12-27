// Author: LarryMeng, User, User, User.
#pragma once

#include <xxx/singleton.h>
#include <butil/logging.h>
#include <iostream>

#include "stat/bvar_request_recorder.h"
#include "stat/alarm_manager.h"

#include "thread_base.h"
#include "cache/async_msg_cache.h"
#include "tools/utils.h"

#define PB_SPEED_INCREMENT_RATIO 1.5
#define PB_SPEED_DECREASE_RATIO 2
#define PB_INCREMENT_LOST_RATIO 0.8
#define PB_DECREASE_LOST_RATIO 0.5

/**
 * 动态速度控制线程
 */
class DynamicSpeedManager : public ThreadBase {
 public:
    DynamicSpeedManager()
        : ThreadBase("DynamicSpeedManager"), _cur_qps_limit(100000), _min_qps_limit(2000), _max_qps_limit(100000) {}

    void Init(int min_qps_limit, int max_qps_limit) {
        _cur_qps_limit = max_qps_limit;
        _min_qps_limit = min_qps_limit;
        _max_qps_limit = max_qps_limit;
        delay_         = 1000 * 60;  // 延迟60毫秒
    }

 protected:
    /**
     * @brief 具体的处理逻辑
     *
     * @param `b_first` 是否第一次加载
     */
    void HandleImpl(bool b_first) override {
        // 每分钟1次速度控制
        speedControl();

        // 每分钟打印一次memcache大小与文件缓存大小日志
        uint64_t mem_cache_size = xxx::Singleton<AsyncMsgCache>::get()->GetBytes();
        uint64_t delay_size     = xxx::Singleton<AsyncMsgCache>::get()->GetCacheFilesSize();
        LOG(INFO) << "current mem_cache_size=" << Utils::HumanSize(mem_cache_size)
                  << " file_cache_size=" << Utils::HumanSize(delay_size);

        // 每分钟上报一次delay数据，用于多维监控
        xxx::Singleton<PbAlarmManager>::get()->ReportDelay();
    }

 private:
    void speedControl() {
        // 最近一分钟内: 来自客户端(包括brpc和http)的请求数.
        int last_request = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinRequest();
        // 最近一分钟内: 客户端的请求正常发送（即没有进入文件缓存）的记录数
        int last_send_normal = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinSendNormal();
        // 最近一分钟内: 客户端的请求在内存超时重传的次数
        int last_send_timeout = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinSendTimeout();
        // 最近一分钟内: 客户端的请求在文件缓存里重传的次数
        int last_send_backup = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinSendBackup();
        int last_send        = last_send_normal + last_send_timeout + last_send_backup;
        // 最近一分钟内: BE成功回复的记录数
        int last_res = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinResponse();
        // 最近一分钟内: BE失败回复的记录数
        int last_fail = xxx::Singleton<PbBvarRequestRecorder>::get()->GetLastMinFail();

        xxx::Singleton<PbAlarmManager>::get()->RequestBe(last_send, last_fail);
        LOG(INFO) << "last minute metric: req=" << last_request << " normal=" << last_send_normal
                  << " timeout=" << last_send_timeout << " backup=" << last_send_backup << " resp=" << last_res
                  << " fail=" << last_fail << " base=" << xxx::Singleton<AsyncMsgCache>::get()->GetDatumQps()
                  << " remain=" << xxx::Singleton<AsyncMsgCache>::get()->GetRemainQps();

        // 若答复的记录数大于发送的记录*PB_INCREMENT_LOST_RATIO，并且当前qps小于最大限制，则增加qps
        if (last_res >= last_send * PB_INCREMENT_LOST_RATIO && _cur_qps_limit < _max_qps_limit) {
            // 增加qps的大小为当前qps*PB_SPEED_INCREMENT_RATIO
            int qps = _cur_qps_limit * PB_SPEED_INCREMENT_RATIO;
            if (qps > _max_qps_limit) qps = _max_qps_limit;

            LOG(INFO) << "increment qps limit, last_qps:" << _cur_qps_limit << ", cur_qps:" << qps;
            _cur_qps_limit = qps;
            xxx::Singleton<AsyncMsgCache>::get()->ResetDatumQps(qps);
        } else if (last_res < last_send * PB_DECREASE_LOST_RATIO && _cur_qps_limit > _min_qps_limit) {
            // 若答复的记录数小于发送的记录*PB_DECREASE_LOST_RATIO，并且当前qps大于最小限制，则降低qps
            // 降低qps的大小为当前qps*PB_SPEED_DECREASE_RATIO
            int qps = _cur_qps_limit / PB_SPEED_DECREASE_RATIO;
            if (qps < _min_qps_limit) qps = _min_qps_limit;
            LOG(INFO) << "decrease qps limit, last_qps:" << _cur_qps_limit << ", cur_qps:" << qps;
            _cur_qps_limit = qps;
            xxx::Singleton<AsyncMsgCache>::get()->ResetDatumQps(qps);
        }
        // 一般降低的比值会比增加的比值大，缓增加快降低
    }

 private:
    int _cur_qps_limit;
    int _min_qps_limit;
    int _max_qps_limit;
};
