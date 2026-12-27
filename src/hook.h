// 在插入点改写一条跳转，先保存现场、调用回调，再执行被搬走的指令并跳回原处。
#pragma once
#include <cstdint>
#include <string>

#include "locate.h"

namespace charge {

// 插入点处的整数寄存器，顺序就是跳板压栈后的内存布局。
struct Registers {
#ifdef _WIN64
    std::uint64_t r15, r14, r13, r12, r11, r10, r9, r8, di, si, bp, bx, dx, cx, ax, flags;
#else
    std::uint32_t di, si, bp, sp_after_flags, bx, dx, cx, ax, flags;
    std::uint32_t sp() const { return sp_after_flags + 4; }
#endif
};

// keep 是引擎算出的系数，回调改写它，引擎随后使用改写后的值。原版的系数在栈上，keep 为空。
using Callback = void(__cdecl*)(const Registers& registers, float* keep);

// 只写入本进程的内存，磁盘上的程序不变。失败时返回 false，不留下任何改动。
bool install(Abi abi, std::uintptr_t hook, std::size_t covered, Callback callback, std::string& error);

}  // namespace charge
