#include "brpc_logger_factory.h"
#include "brpc_logger_factory_impl.h"

BrpcLoggerFactory::BrpcLoggerFactory(pulsar::Logger::Level level) : impl_(new BrpcLoggerFactoryImpl(level)) {}

BrpcLoggerFactory::~BrpcLoggerFactory() {}

pulsar::Logger* BrpcLoggerFactory::getLogger(const std::string& fileName) { return impl_->getLogger(fileName); }
