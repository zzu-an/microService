/************************************************************************
 * 文件名：thread__impl.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "util/thread_impl.hh"

//
// void func() {
//
// 	std::cout<<"当前os id:"<<get_os_thread_id()<<std::endl;
// 	std::cout<<"当前std id:"<<get_std_thread_tid()<<std::endl;
// 	auto p1 = std::thread([]() {
// 		std::cout<<"当前os id:"<<get_os_thread_id()<<std::endl;
// 		std::cout<<"当前std id:"<<get_std_thread_tid()<<std::endl;
// 	});
//
// 	auto p2 = std::thread([]() {
// 		std::cout<<"当前os id:"<<get_os_thread_id()<<std::endl;
// 		std::cout<<"当前std id:"<<get_std_thread_tid()<<std::endl;
// 	});
//
// 	auto p3 = std::thread([]() {
// 		std::cout<<"当前os id:"<<get_os_thread_id()<<std::endl;
// 		std::cout<<"当前std id:"<<get_std_thread_tid()<<std::endl;
// 	});
//
// 	auto p4 = std::thread([]() {
// 		std::cout<<"当前os id:"<<get_os_thread_id()<<std::endl;
// 		std::cout<<"当前std id:"<<get_std_thread_tid()<<std::endl;
// 	});
//
// 	while (true){}
// }