// 从游戏内存里读出一次撞击，再把结果写回去。只有这里和 hook.cpp 接触游戏的结构。
#pragma once
#include "hook.h"
#include "inputs.h"
#include "locate.h"

namespace charge {

struct Contact {
    Hit hit;
    std::uintptr_t horse = 0;      // 坐骑的地址
    float* keep = nullptr;         // 引擎的系数，写回这里
    std::uint8_t* rear = nullptr;  // 是否允许人立急停，写回这里
};

// 只有单机战斗里速度够快、撞得倒人的接触才算撞击，其余返回 false，由引擎照常处理。
bool read_contact(const Target& target, const Registers& registers, float* keep, Contact& contact);

}  // namespace charge
