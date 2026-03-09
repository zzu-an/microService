cmake_minimum_required(VERSION 3.28)
project(microservices)

set(CMAKE_CXX_STANDARD 20)

enable_testing()
find_package(GTest REQUIRED)


aux_source_directory(event/ event_var)
aux_source_directory(util/ util_var)
aux_source_directory(log/ log_var)
aux_source_directory(timer/ timer_var)
aux_source_directory(coro/ coro_var)




add_executable(microservices main.cc ${util_var} ${log_var} ${timer_var}
        log/mpsc_queue.hh
        log/ring_buffer.hh
        log/format.hh
        util/thread_impl.hh
        log/log_interface.hh
        log/log_single_thread.h
        coro/future/channel.hh
        coro/future/guard.hh
        util/lock_free_queue.hh
        coro/sync/latch.hh
        coro/executor/schedule.hh
        pool/memory/object_pool.hh
        timer/timer.hh
        event/epoll.hh
        pool/memory/slab_tier.hh
        pool/memory/slice.hh
        pool/memory/memory_pool.hh
        Business/atomBase.hh
)

add_executable(microtest ${util_var} ${log_var} ${coro_var}
        log/log_single_thread.h
#         test/coro_test.cc
#        test/lock_free_queue.cc
        test/thread_transfer.cc
)
target_link_libraries(microtest GTest::gtest GTest::gtest_main pthread)

target_include_directories(microtest PRIVATE ${CMAKE_SOURCE_DIR})
target_include_directories(microservices PRIVATE ${CMAKE_SOURCE_DIR})

add_subdirectory(third/fmt)
target_link_libraries(microservices PRIVATE fmt::fmt)



add_executable(claude_pool claude/pool/memory_pool.hh
        claude/pool/slice_bufer.hh
        claude/pool/slice_chance.hh
        claude/pool/spsc_queue.hh
        claude/pool/example.cpp)
target_include_directories(claude_pool PRIVATE ${CMAKE_SOURCE_DIR}/claude/pool)