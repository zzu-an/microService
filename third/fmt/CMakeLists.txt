cmake_minimum_required(VERSION 3.8)
project(fmt LANGUAGES CXX)

# === 选项（按需开启）===
option(FMT_MODULE "Build as C++20 module" OFF)
option(FMT_OS "Include OS-specific APIs (e.g., file output)" ON)
option(FMT_HEADER_ONLY "Build as header-only" OFF)

# === 版本提取（从 base.h）===
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/fmt/base.h" _base_h)
string(REGEX MATCH "FMT_VERSION ([0-9]+)([0-9][0-9])([0-9][0-9])" _ ${_base_h})
math(EXPR FMT_VERSION_MAJOR "${CMAKE_MATCH_1}")
math(EXPR FMT_VERSION_MINOR "${CMAKE_MATCH_2}")
math(EXPR FMT_VERSION_PATCH "${CMAKE_MATCH_3}")
set(FMT_VERSION "${FMT_VERSION_MAJOR}.${FMT_VERSION_MINOR}.${FMT_VERSION_PATCH}")

# === 源文件 ===
set(FMT_HEADERS
        include/fmt/args.h
        include/fmt/base.h
        include/fmt/chrono.h
        include/fmt/color.h
        include/fmt/compile.h
        include/fmt/core.h
        include/fmt/format.h
        include/fmt/format-inl.h
        include/fmt/os.h
        include/fmt/ostream.h
        include/fmt/printf.h
        include/fmt/ranges.h
        include/fmt/std.h
        include/fmt/xchar.h
)

set(FMT_SOURCES src/format.cc)
if(FMT_OS AND NOT FMT_HEADER_ONLY)
  list(APPEND FMT_SOURCES src/os.cc)
endif()

# === 构建库 ===
if(FMT_HEADER_ONLY)
  add_library(fmt INTERFACE)
  target_compile_definitions(fmt INTERFACE FMT_HEADER_ONLY=1)
else()
  add_library(fmt ${FMT_SOURCES} ${FMT_HEADERS})
  target_compile_features(fmt PUBLIC cxx_std_11)
endif()

# === 公共配置 ===
target_include_directories(fmt PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

if(FMT_OS AND NOT FMT_HEADER_ONLY)
  target_compile_definitions(fmt PRIVATE FMT_OS=1)
endif()

# === 别名（方便使用 fmt::fmt）===
add_library(fmt::fmt ALIAS fmt)

# === 可选：安装规则（如不需要可删除）===
if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME AND NOT CMAKE_SKIP_INSTALL_RULES)
  include(GNUInstallDirs)
  install(TARGETS fmt
          EXPORT fmt-targets
          LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
          ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
          PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/fmt
  )
  install(EXPORT fmt-targets
          NAMESPACE fmt::
          DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/fmt
  )
endif()