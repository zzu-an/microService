#!/bin/bash
# 开启严格模式：遇到任何错误立即退出，未定义的变量报错
set -euo pipefail

# 定义颜色输出，方便在终端查看构建进度
GREEN='\033[0;32m'
RED='\033[0;31m'
NC='\033[0m' # No Color

# 定义路径变量，方便后续修改
BUILD_DIR="cmake-build-debug"
SOURCE_DIR="/home/an/worksp/microservice"
CMAKE_BIN="/home/linuxbrew/.linuxbrew/bin/cmake"
NINJA_BIN="/usr/bin/ninja"
CLANG_C="/home/linuxbrew/.linuxbrew/bin/clang"
CLANG_CXX="/home/linuxbrew/.linuxbrew/bin/clang++"
VCPKG_TRIPLET="arm64-linux-clang"

echo -e "${GREEN}[1/3] Cleaning previous build directory...${NC}"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

echo -e "${GREEN}[2/3] Configuring project with CMake...${NC}"
"$CMAKE_BIN" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
    -DCMAKE_C_COMPILER="$CLANG_C" \
    -DCMAKE_CXX_COMPILER="$CLANG_CXX" \
    -DVCPKG_TARGET_TRIPLET="$VCPKG_TRIPLET" \
    -G Ninja \
    -S "$SOURCE_DIR" \
    -B "$BUILD_DIR"

echo -e "${GREEN}[3/3] Building project with Ninja...${NC}"
"$NINJA_BIN" -C "$BUILD_DIR" -j$(nproc)

echo -e "${GREEN}✅ Build completed successfully!${NC}"
