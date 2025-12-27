cmake_minimum_required(VERSION 3.0)

set(THIRDPARTY_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../../recsys_framework/thirdparty/)
# set(PROTOBUF_PROTOC_EXECUTABLE ${THIRDPARTY_PATH}/bin/protoc)

FIND_PACKAGE (Threads REQUIRED)

# 查找 Protobuf
list(INSERT CMAKE_FIND_ROOT_PATH 0 ${THIRDPARTY_PATH})
find_package(Protobuf REQUIRED)
if (EXISTS ${PROTOBUF_PROTOC_EXECUTABLE})
    message(STATUS "Found PROTOBUF Compiler: ${PROTOBUF_PROTOC_EXECUTABLE}")
else ()
    message(FATAL_ERROR "Could not find PROTOBUF Compiler")
endif ()

# 调试信息
set(CMAKE_CXX_FLAGS   "-g")
# 开启所有警告
set(CMAKE_CXX_FLAGS   "-Wall")

# 头文件
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../src/sendlog)
include_directories(${THIRDPARTY_PATH}/include)
include_directories(${PROTOBUF_INCLUDE_DIRS})
include_directories(${CMAKE_CURRENT_BINARY_DIR})  # 生成的.pb.h位于build目录下
# 变量`PROTOS`表示所有的proto文件
file(GLOB PROTOS "${CMAKE_CURRENT_SOURCE_DIR}/../proto/logutil.proto")
# 根据pb文件生成C++代码
protobuf_generate_cpp(PB_SRCS PB_HDRS ${PROTOS})
# message(STATUS ${PB_SRCS})
# message(STATUS ${PB_HDRS})
# 源文件
aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/../src/sendlog/logutil SRCS)
# 使用"对象库"避免重复编译目标文件
add_library(common_objs OBJECT ${SRCS} ${PB_SRCS})

# 测试函数
function(logutil_test test_name)
    # 编译目标：各个单元测试
    add_executable(${test_name} "${CMAKE_CURRENT_SOURCE_DIR}/test/${test_name}.cpp" $<TARGET_OBJECTS:common_objs>)
    target_link_libraries(${test_name} 
        ${THIRDPARTY_PATH}/lib/libboost_thread.a
        ${THIRDPARTY_PATH}/lib/libboost_system.a
        ${THIRDPARTY_PATH}/lib/libboost_filesystem.a
        ${THIRDPARTY_PATH}/lib/libboost_chrono.a
        ${THIRDPARTY_PATH}/lib/libboost_atomic.a
        ${CMAKE_THREAD_LIBS_INIT}
        ${PROTOBUF_LIBRARIES}
        ${THIRDPARTY_PATH}/lib/libjsoncpp.a
    )
    # 源文件
    target_sources(${test_name}
      PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/test/env.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/test/env.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/test/testharness.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/test/testharness.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/test/random.h"
    )
endfunction(logutil_test)

logutil_test("status_test")
logutil_test("posix_file_test")
logutil_test("coding_test")
logutil_test("crc32c_test")
logutil_test("block_test")
logutil_test("fixed_test")
logutil_test("batch_writer_test")
logutil_test("util_test")
logutil_test("failed_manager_test")
logutil_test("succ_manager_test")
logutil_test("wal_manager_test")
logutil_test("curr_min_ptr_test")

