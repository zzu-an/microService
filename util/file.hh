/************************************************************************
 * 文件名：file.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <iostream>
#include <string>
#include <filesystem>

#define GET_DIR(file) std::filesystem::path(file).parent_path().string()
