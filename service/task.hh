#pragma once
#include <cassert>
#include <cstdint>
#include <queue>
#include <stdexcept>
#include <string>
#include <vector>
// #include "../socket/channel.hh"


struct TaskContext {
    // Channel channel;
    int fd;
};


struct Task{
    using Fn = void(*)(void*);
    Fn fn;
    void* arg;// unique_ptr

    Task* next;
};



