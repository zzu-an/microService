/************************************************************************
 * 文件名：byteSerialize.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "argtype.hh"
#include "SpscByteQueue.hh"
#include "format.hh"


using ByteMeta = SpscByteQueue<>::Meta;

// 已经尽量优化了 剩下的 看使用者了 不可避免的问题了
class Serializer {
public:

    static void serialize(ByteMeta& meta,std::vector<Arg> t) {
        for (const auto& a : t) {
            // std::cout<<"append" <<"\n";
            switch (a.type) {
                case ArgType::INT:
                    write_byte(meta, &a.i, sizeof(int));
                    break;
                case ArgType::SIZE_T:
                    write_byte(meta,&a.u,sizeof(size_t));
                    break;
                case ArgType::DOUBLE:
                    write_byte(meta, &a.d, sizeof(double));
                    break;
                case ArgType::STRING_VIEW:
                    write_byte(meta, &a.str.len, sizeof(uint32_t));
                    write_byte(meta, a.str.data, a.str.len);
                    break;
            }
        }
    }

    static void write_byte(ByteMeta& meta,const void* data,size_t len) {
        SpscByteQueue<>::append(meta,data,len);
    }

    static Arg read_byte(ByteMeta& meta,ArgType type) {
        Arg arg{};
        switch (type) {
            case ArgType::DOUBLE: {
                arg.type = ArgType::DOUBLE;
                auto ptr = SpscByteQueue<>::remove(meta,sizeof(double));
                if (ptr) {
                    memcpy(&arg.d,ptr,sizeof(double));
                }else {
                    arg.d = 0.0;
                }
                break;
            }
            case ArgType::INT: {
                arg.type = ArgType::INT;
                auto ptr = SpscByteQueue<>::remove(meta,sizeof(int));

                if (ptr) {
                    memcpy(&arg.i,ptr,sizeof(int));
                }else {
                    arg.i = 0;
                }

                break;
            }
            case ArgType::SIZE_T: {
                arg.type = ArgType::SIZE_T;
                auto ptr = SpscByteQueue<>::remove(meta,sizeof(size_t));

                if (ptr) {
                    memcpy(&arg.u,ptr,sizeof(size_t));
                }else {
                    arg.u = 0u;
                }

                break;
            }
            case ArgType::STRING_VIEW: {
                arg.type = ArgType::STRING_VIEW;
                arg.str.len = 0;
                arg.str.data = nullptr;

                auto ptr_len = SpscByteQueue<>::remove(meta, sizeof(arg.str.len));
                if (!ptr_len) {
                    break;
                }

                uint32_t len = 0;
                std::memcpy(&len, ptr_len, sizeof(len));

                auto ptr_str = SpscByteQueue<>::remove(meta, len);
                if (!ptr_str) {
                    break;
                }

                arg.str.len = len;
                arg.str.data = ptr_str;
                break;
            }
            default:
                assert("Unknown ArgType");
        }
        return arg;
    }

    /*
     * 数据指针 + 数据长度
     */
    static fmt::memory_buffer deserialize(ByteMeta& meta) {
        auto Arg = read_byte(meta,ArgType::SIZE_T);
        auto format_id = Arg.u;


        auto arg_type = LogFormat::instance()->vec_format[format_id];

        auto fmt = "{}"+arg_type.first;// prefix + __VA_ARGS__

        fmt::memory_buffer buf;



        fmt::dynamic_format_arg_store<fmt::format_context> store;


        format_prefix prefix;
        prefix.level_log = read_byte(meta,ArgType::INT).i;
        prefix.now = read_byte(meta,ArgType::SIZE_T).u;
        prefix.thread_id = read_byte(meta,ArgType::SIZE_T).u;
        prefix.line = read_byte(meta,ArgType::INT).i;
        prefix.file_name = read_byte(meta,ArgType::STRING_VIEW).str.convert_string_view();
        prefix.func_name = read_byte(meta,ArgType::STRING_VIEW).str.convert_string_view();

        store.push_back(prefix);

        for (auto type:arg_type.second) {
            store.push_back(read_byte(meta,type));
        }
        fmt::vformat_to(std::back_inserter(buf),fmt,store);
        return buf;
    }

};


