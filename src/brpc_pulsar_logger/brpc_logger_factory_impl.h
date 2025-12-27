// Author: Meng
#pragma once

#include <pulsar/Logger.h>

#include "brpc_logger.h"

class BrpcLoggerFactoryImpl {
 public:
    BrpcLoggerFactoryImpl(pulsar::Logger::Level level) : level_(level) {}

    pulsar::Logger* getLogger(const std::string& fileName) { return new BrpcLogger(fileName, level_); }

 private:
    pulsar::Logger::Level level_;
};

