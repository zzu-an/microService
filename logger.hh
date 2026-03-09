/************************************************************************
 * 文件名：logger.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <fmt/format.h>
#include <fmt/base.h>
#include <fmt/chrono.h>
#include <fmt/ranges.h>



class Logger {
public:
	static Logger instance() {
		static Logger logger = Logger();
		return logger;
	}

	 
};