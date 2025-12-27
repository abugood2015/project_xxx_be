cmake_minimum_required(VERSION 3.0)
project(xxx)

# 可执行程序名
set(BIN_NAME "xxx_http_backend_d")

# tcmalloc会导致性能下降
option(close_tcmalloc "This is a option for on/off tcmalloc,default OFF for open tcmalloc" ON)

set(BASIS_LIBS ${CMAKE_DENPEND_DIR}/basis_libs)
# 包含全局的设置
include(${BASIS_LIBS}/global.cmake)

# 本项目的包含路径
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/direct)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/msg_retry)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/include)
include_directories(${BASIS_LIBS}/thirdparty/include)
include_directories(${xxx_PATH})
include_directories(${CMAKE_DENPEND_DIR}/xxx_imserver/imserver)


# 增加项目相关宏定义
add_definitions(-D__USE_BSD)
# set(CMAKE_BUILD_TYPE None) 

# 项目代码
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/tools TOOLS_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/encoder ENCODER_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/exception EXCEPTION_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/im_common IM_COMMON_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/ipdb IPDB_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/zstd_helper ZSTD_HELPER_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/double_buffering DOUBLE_BUFFER_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/db               DB)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/xxxlive_faker   xxxLIVE_FAKER)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/wechat_robot     WECHAT_ROBOT)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/debug_log DEBUG_LOG)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb/cache  YY_TO_PB_CACHE)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb/client YY_TO_PB_CLIENT)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb/stat   YY_TO_PB_STAT)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb/thread YY_TO_PB_THREAD)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/yy_to_pb/event  YY_TO_PB_EVENT)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct                     DIRECT)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/msg_retry	        DIRECT_MSG_RETRY_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/msg_retry/log_util	DIRECT_LOG_UTIL_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/msg_retry/logutil	DIRECT_LOGUTIL_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/mq_cluster	        DIRECT_MQ_CLUSTER_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/mq_cluster/kafka    DIRECT_KAFKA_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/direct/mq_cluster/pulsar   DIRECT_PULSAR_SRCS)
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src/brpc_pulsar_logger         BRPC_PULSAR_LOGGER)

list(APPEND SRCS ${TOOLS_SRCS})
list(APPEND SRCS ${ENCODER_SRCS})
list(APPEND SRCS ${EXCEPTION_SRCS})
list(APPEND SRCS ${IM_COMMON_SRCS})
list(APPEND SRCS ${IPDB_SRCS})
list(APPEND SRCS ${ZSTD_HELPER_SRCS})
list(APPEND SRCS ${DOUBLE_BUFFER_SRCS})
list(APPEND SRCS ${DB})
list(APPEND SRCS ${xxxLIVE_FAKER})
list(APPEND SRCS ${WECHAT_ROBOT})
list(APPEND SRCS ${DEBUG_LOG})
list(APPEND SRCS ${YY_TO_PB_CACHE})
list(APPEND SRCS ${YY_TO_PB_CLIENT})
list(APPEND SRCS ${YY_TO_PB_STAT})
list(APPEND SRCS ${YY_TO_PB_THREAD})
list(APPEND SRCS ${YY_TO_PB_EVENT})
list(APPEND SRCS ${DIRECT})
list(APPEND SRCS ${DIRECT_MSG_RETRY_SRCS})
list(APPEND SRCS ${DIRECT_LOG_UTIL_SRCS})
list(APPEND SRCS ${DIRECT_LOGUTIL_SRCS})
list(APPEND SRCS ${DIRECT_MQ_CLUSTER_SRCS})
list(APPEND SRCS ${DIRECT_KAFKA_SRCS})
list(APPEND SRCS ${DIRECT_PULSAR_SRCS})
list(APPEND SRCS ${BRPC_PULSAR_LOGGER})

# 添加引用动态库路径
link_directories(${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/lib)

# 添加依赖代码
add_xxx_source(xxx_SRCS xxx_LIBS DAEMON NAMEAGENT MYSQL GENERAL ALARM LOG CONFIG UTILS REDIS)

# 本项目依赖的库名
#${THIRDLIB_PATH}/
list(APPEND libs libmysqlcppconn-static.a)
list(APPEND libs libjsoncpp.a)
list(APPEND libs libboost_thread.a)
list(APPEND libs libboost_system.a)
list(APPEND libs libboost_filesystem.a)
list(APPEND libs libboost_chrono.a)
list(APPEND libs libboost_atomic.a)
list(APPEND libs libboost_regex.a)
list(APPEND libs libprotobuf.a)
list(APPEND libs libsnappy.a)
list(APPEND libs librdkafka.a)
list(APPEND libs librdkafka++.a)
list(APPEND libs libpulsar.3.4.2.1.a)
list(APPEND libs libcurl.a)
list(APPEND libs libzstd.a)
list(APPEND libs libfmt.a)

# # 为本项目的 proto 生成 protobuf 编译语句
# file(GLOB PROTOS "${CMAKE_CURRENT_SOURCE_DIR}/proto/*.proto" "${CMAKE_BINARY_DIR}/proto/*.proto")
# protobuf_generate_cpp(PB_SRCS PB_HDRS ${PROTOS} ${BREC_PROTOS} )

# 本项目自定义的pb文件
file(GLOB SVR_PROTOS "${CMAKE_CURRENT_SOURCE_DIR}/proto/*.proto")
# 生成pb代码
protobuf_generate_cpp(PB_SRCS PB_HDRS ${SVR_PROTOS})

# 客户端接口
file(GLOB CLIENT_PROTO "${CMAKE_CURRENT_SOURCE_DIR}/proto/xxx_pb.proto")
# 生成: 调用Be服务的proto对应的client.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/client)
auto_gen_client_code(${CMAKE_CURRENT_SOURCE_DIR}/client ${CMAKE_CURRENT_SOURCE_DIR}/proto "${CLIENT_PROTO}")

# 客户端源文件查找路径
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/client CLIENT_PB_SRCS)

# 生成.o文件
add_library(common_objs OBJECT ${SRCS}  ${PB_SRCS} ${xxx_SRCS} ${CLIENT_PB_SRCS})

# 编译选项
SET(CMAKE_CXX_FLAGS         "-Wno-mismatched-tags")
SET(CMAKE_CXX_FLAGS         "-Wno-deprecated-declarations")
SET(CMAKE_CXX_FLAGS_RELEASE "-Wno-mismatched-tags")
SET(CMAKE_CXX_FLAGS_RELEASE "-Wno-deprecated-declarations")
set(CMAKE_CXX_FLAGS         "${CMAKE_CXX_FLAGS} -std=c++11")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O2 -DNDEBUG -std=c++11")

# 编译目标：主程序
add_executable(${BIN_NAME} "${CMAKE_CURRENT_LIST_DIR}/main.cpp" $<TARGET_OBJECTS:common_objs>)
target_link_libraries(${BIN_NAME} ${libs} ${LIB_BRPC_xxx_LIBS} ${xxx_LIBS})

