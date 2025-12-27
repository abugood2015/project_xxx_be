// Author: Meng
#pragma once

#include <pulsar/Logger.h>
#include <butil/logging.h>

class BrpcLogger : public pulsar::Logger {
 public:
    BrpcLogger(const std::string &filename, Level level) : filename_(filename), level_(level) {}

    bool isEnabled(Level level) override { return level >= level_; }

    void log(Level level, int line, const std::string &message) override {
        // 将 pulsar 日志级别映射到 brpc 日志级别
        switch (level) {
            case pulsar::Logger::LEVEL_DEBUG:
                LOG(INFO) << filename_ << ":" << line << " | " << message;
                break;
            case pulsar::Logger::LEVEL_INFO:
                LOG(INFO) << filename_ << ":" << line << " | " << message;
                break;
            case pulsar::Logger::LEVEL_WARN:
                LOG(WARNING) << filename_ << ":" << line << " | " << message;
                break;
            case pulsar::Logger::LEVEL_ERROR:
                LOG(ERROR) << filename_ << ":" << line << " | " << message;
                break;
            default:
                LOG(INFO) << filename_ << ":" << line << " | " << message;
                break;
        }
    }

 private:
    const std::string filename_;
    const Level level_;
};

