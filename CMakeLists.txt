cmake_minimum_required(VERSION 3.28)
project(microservices)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # 必须放在前面


## Debug 信息
#set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g")
#
## 导出符号（关键！）
#set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -rdynamic")

#set(CMAKE_C_COMPILER /opt/homebrew/opt/llvm/bin/clang)
#set(CMAKE_CXX_COMPILER /opt/homebrew/opt/llvm/bin/clang++)
#execute_process(
#        COMMAND xcrun --show-sdk-path
#        OUTPUT_VARIABLE MACOS_SDK_PATH
#        OUTPUT_STRIP_TRAILING_WHITESPACE
#)

#set(CMAKE_OSX_SYSROOT ${MACOS_SDK_PATH})
#
#
#add_compile_options(-isysroot ${MACOS_SDK_PATH})
#add_link_options(-isysroot ${MACOS_SDK_PATH})
# 关闭 modules scanning
#set(CMAKE_CXX_SCAN_FOR_MODULES OFF)



#set(CMAKE_TOOLCHAIN_FILE "/home/an/vcpkg/scripts/buildsystems/vcpkg.cmake")

#set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -rdynamic")




# 指定 vcpkg toolchain 文件
set(CMAKE_TOOLCHAIN_FILE "/home/an/vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE FILEPATH "")
include(${CMAKE_TOOLCHAIN_FILE})


if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(STATUS "Using Clang with libstdc++")
#    add_compile_options(-fcoroutines) # 这个会全局污染 与 继承
endif()



enable_testing()
find_package(Protobuf REQUIRED)
find_package(GTest REQUIRED)
#find_package(CXX REQUIRED)  # 会自动检测 libc++

aux_source_directory(event/ event_var)
aux_source_directory(util/ util_var)
aux_source_directory(log/ log_var)
aux_source_directory(timer/ timer_var)
aux_source_directory(coro/ coro_var)
aux_source_directory(socket/ socket_var)
aux_source_directory(analysis/ analysis_var)
aux_source_directory(proto/ proto_var)

add_subdirectory(build)


add_subdirectory(third/fmt)


get_target_property(FMT_INCLUDE_DIRS fmt::fmt INTERFACE_INCLUDE_DIRECTORIES)


#add_custom_target(
#        run_codegen
#        COMMAND codegen_service
#            -p ${CMAKE_BINARY_DIR}
#            ${CMAKE_SOURCE_DIR}/Business/atomTest.cc
#        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
#        DEPENDS codegen_service
#        COMMENT "Running AST code generater..."
#)



# src
file(GLOB BUILD_FILES ${CMAKE_SOURCE_DIR}/Business/*)
# dst
set(GENERATED_DIR
        ${CMAKE_BINARY_DIR}/generated
)
file(MAKE_DIRECTORY ${GENERATED_DIR})
set(GENERATE_STAMP ${GENERATED_DIR}/codegen.stamp)

add_custom_command(
        OUTPUT ${GENERATE_STAMP} ${GENERATED_DIR}/all_routes.cpp

        COMMAND ${CMAKE_COMMAND} -E make_directory ${GENERATED_DIR}

        COMMAND
            codegen_service  -p ${CMAKE_BINARY_DIR} -d ${GENERATED_DIR} ${BUILD_FILES} -- -std=c++20 -I${CMAKE_SOURCE_DIR} -I${CMAKE_SOURCE_DIR}/third/fmt/include

        COMMAND ${CMAKE_COMMAND} -E touch ${GENERATE_STAMP}


        DEPENDS codegen_service
#        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Running AST code generater..."
)

add_custom_target(run_codegen
        DEPENDS ${GENERATE_STAMP}
)

set(GENERATED_SRC
        ${GENERATED_DIR}/all_routes.cpp
        coro/future/schedule_to_executor.hh
        util/Condition.hh
        coro/future/sync_future.hh
        coro/future/sync_return.hh
        pool/thread/thread_define.hh
        analysis/http_parse.h
        analysis/transmit/transport.hh
        )

add_executable(client_test client/main.cc)

add_executable(microservices main.cc ${util_var} ${log_var} ${timer_var} ${socket_var} ${analysis_var} ${proto_var}
        log/format.hh
        util/thread_impl.hh
        log/log_interface.hh
        log/log_single_thread.h
        coro/future/channel.hh
        coro/future/guard.hh
        util/lock_free_queue.hh
        # coro/util/latch.hh
        coro/executor/schedule.hh
        pool/memory/object_pool.hh
#        timer/timer.hh
#        event/epoll.hh
        pool/memory/slab_tier.hh
        pool/memory/slice.hh
        pool/memory/memory_pool.hh
        pool/thread/thread_pool.hh
        Business/atomBase.hh
        Business/atomDefine.hh
        Business/atomTest.hh
        routes/routes.hh
        ${GENERATED_SRC}
        util/file.hh
        log/log_producer.hh
        log/log_consumer.hh
        log/byteSerialize.hh
        log/argtype.hh
        log/SpscByteQueue.hh
        log/LogCfg.hh
        util/func_stack.hh
        socket/handler.hh
        socket/handler.cc
        socket/connection.hh
        event/looper.hh
        socket/notifier.hh
        socket/notifier.cc
        util/RWlock_cc.hh
        util/RWlock.hh
        third/refl/refl.hpp
        third/refl/reflectToString.hh
        util/red_black.hh
        util/red_black.hh
        timer/timer_manager.hh
        pool/thread/thread_context.hh
        pool/thread/thread_context.cc
        timer/timer_awaiter.hh
        timer/timer_util.hh
        analysis/Buffer.hh
        analysis/session/session.hh
        analysis/session/http1_session.hh
        analysis/transmit/tcp_transport.hh
        coro/future/connection.hh
        socket/connection.cc
        analysis/TBuffer.hh
        analysis/session/http1_session.cc
        coro/util/connection.hh
)


# 检查编译器是否支持 LTO / IPO

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if(ipo_supported)
    message(STATUS "IPO/LTO supported")
    set_property(
            TARGET microservices
            PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
    )
else()
    message(STATUS "IPO/LTO not supported: ${ipo_error}")
endif()

add_dependencies(microservices run_codegen)

# 只匹配特定扩展名








add_executable(microtest ${util_var} ${log_var} ${coro_var}
        log/log_single_thread.h
#         test/coro_test.cc
#        test/lock_free_queue.cc
        test/thread_transfer.cc
        test/routes_reg.cc
#        test/log.cc
        test/log_test.cc
        third/refl/refl.hpp
        third/refl/reflectToString.hh
        pool/thread/thread_pool.hh
        util/red_black.hh
        test/analysis/http_test.cc
)
target_link_libraries(microtest PRIVATE GTest::gtest GTest::gtest_main pthread fmt::fmt)

target_include_directories(microtest PRIVATE ${CMAKE_SOURCE_DIR})
target_include_directories(microservices PRIVATE ${CMAKE_SOURCE_DIR} ${util_var} ${socket_var})



target_link_libraries(microservices PRIVATE fmt::fmt ${Protobuf_LIBRARIES})




target_link_libraries(microtest PRIVATE fmt::fmt)


target_compile_options(microservices PRIVATE
        $<$<CXX_COMPILER_ID:Clang>:-fcoroutines>
)

target_compile_options(microtest PRIVATE
        $<$<CXX_COMPILER_ID:Clang>:-fcoroutines>
)



#add_executable(claude_pool claude/pool/memory_pool.hh
#        claude/pool/slice_bufer.hh
#        claude/pool/slice_chance.hh
#        claude/pool/spsc_queue.hh
#        claude/pool/example.cpp)
#targetinclude_directories(claude_pool PRIVATE ${CMAKE_SOURCE_DIR}/claude/pool)

#add_subdirectory(coro/future)