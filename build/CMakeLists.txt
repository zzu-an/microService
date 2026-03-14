cmake_minimum_required(VERSION 3.20)
project(codegen_service)

set(CMAKE_CXX_STANDARD 20)



find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)


include_directories(${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})
include_directories(${CLANG_INCLUDE_DIRS})
enable_language(CXX)

add_definitions(${LLVM_DEFINITIONS})
add_executable(
        codegen_service
        codegen_service.cc
)

target_compile_features(codegen_service PRIVATE cxx_std_20)


target_link_libraries(codegen_service
        clangTooling
        clangFrontend
        clangAST
        clangBasic
)


# generate/CMakeLists.txt
#if(APPLE)
#    execute_process(
#            COMMAND xcrun --show-sdk-path
#            OUTPUT_VARIABLE APPLE_SDK
#            OUTPUT_STRIP_TRAILING_WHITESPACE
#    )
#    message(STATUS "Apple SDK: ${APPLE_SDK}")
#    target_compile_options(codegen_service PRIVATE -isysroot ${APPLE_SDK})
#    target_link_options(codegen_service PRIVATE -isysroot ${APPLE_SDK})
#endif()
