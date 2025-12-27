// Author: Meng
#pragma once

#include <pulsar/Logger.h>

class BrpcLoggerFactoryImpl;

/**
 * #include "brpc_logger_factory.h"
 *
 * ClientConfiguration conf;
 * conf.setLogger(new BrpcLoggerFactory(pulsar::Logger::LEVEL_DEBUG));
 * Client client("pulsar://localhost:6650", conf);
 * ```
 */
class BrpcLoggerFactory : public pulsar::LoggerFactory {
 public:
    explicit BrpcLoggerFactory(pulsar::Logger::Level level = pulsar::Logger::LEVEL_INFO);

    ~BrpcLoggerFactory();

    pulsar::Logger* getLogger(const std::string& fileName) override;

 private:
    std::unique_ptr<BrpcLoggerFactoryImpl> impl_;
};

