// 在真实的可执行内存里拼出一小段和引擎插入点同形的代码，验证跳板改写了系数，且没有动其他寄存器。
#include "hook.h"

#include <windows.h>
#include <xmmintrin.h>

#include <cmath>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "check.h"

using namespace charge;

namespace {

Registers seen;
float seen_keep;

void __cdecl halve(const Registers& registers, float* keep) {
    seen = registers;
    if (keep) {
        seen_keep = *keep;
        *keep *= 0.5f;
    }
    // 用掉所有易失的浮点寄存器
    __m128 a = _mm_set1_ps(9), b = a, c = a, d = a, e = a, f = a;
    for (int i = 0; i < 3; ++i) a = _mm_add_ps(a, b), b = _mm_mul_ps(b, c), c = _mm_sub_ps(c, d), d = _mm_add_ps(d, e), e = _mm_mul_ps(e, f), f = _mm_add_ps(f, a);
    volatile float used = _mm_cvtss_f32(_mm_add_ps(_mm_add_ps(a, b), _mm_add_ps(_mm_add_ps(c, d), _mm_add_ps(e, f))));
    volatile double x = used;
    x = std::pow(x, 2.5) + std::sin(x);
}

std::uint8_t* page(const std::vector<int>& code) {
    auto* at = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    for (std::size_t i = 0; i < code.size(); ++i) at[i] = std::uint8_t(code[i]);
    return at;
}

// 把 before 装进易失的 xmm 寄存器，经过插入点，再存进 after
struct Snapshot {
    float before[8][4], after[8][4];
};

Snapshot numbered() {
    Snapshot s;
    for (int i = 0; i < 32; ++i) {
        s.before[i / 4][i % 4] = float(i + 1);
        s.after[i / 4][i % 4] = 0;
    }
    return s;
}

int survivors(const Snapshot& s, int count) {
    int same = 0;
    for (int i = 0; i < count; ++i) same += std::memcmp(s.before[i], s.after[i], sizeof s.before[i]) == 0;
    return same;
}

void append(std::vector<int>& code, std::initializer_list<int> bytes) { code.insert(code.end(), bytes); }

}  // namespace

#ifdef _WIN64
TEST(hook_preserves_the_other_xmm_registers) {
    // sub rsp,18h; movaps [rsp],xmm6; movups xmm0～5,[rcx+i*16]；插入点是 7 个 nop；movups [rcx+80h+i*16],xmm0～5；恢复并返回
    std::vector<int> code = {0x48, 0x83, 0xEC, 0x18, 0x0F, 0x29, 0x34, 0x24};
    for (int i = 0; i < 6; ++i) append(code, {0x0F, 0x10, 0x41 | i << 3, i * 16});
    std::size_t hook = code.size();
    append(code, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
    for (int i = 0; i < 6; ++i) append(code, {0x0F, 0x11, 0x81 | i << 3, 0x80 + i * 16, 0, 0, 0});
    append(code, {0x0F, 0x28, 0x34, 0x24, 0x48, 0x83, 0xC4, 0x18, 0xC3});
    std::uint8_t* at = page(code);
    std::string error;
    CHECK(install(Abi::x64, reinterpret_cast<std::uintptr_t>(at) + hook, 7, halve, error));
    Snapshot s = numbered();
    reinterpret_cast<void (*)(Snapshot*)>(at)(&s);
    CHECK(survivors(s, 6) == 6);
}

TEST(hook_changes_the_coefficient_and_nothing_else) {
    // float f(rcx = 三个 float 的数组, rdx, r8, xmm3 = 系数)，返回 系数 + 数组[2]
    // push rbx; push rdi; push rbp; push r12; sub rsp,18h; movaps [rsp],xmm6; mov r12,rcx; mov rbx,rdx; mov rdi,r8; mov rbp,1234h; movaps xmm6,xmm3
    // 插入点：movss xmm2,[r12+8]
    // movaps xmm0,xmm6; addss xmm0,xmm2; cmp rbx,rdx; jne 失败; cmp rdi,r8; jne 失败; cmp rbp,1234h; jne 失败; 恢复并返回
    std::uint8_t* code = page({
        0x53, 0x57, 0x55, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x18, 0x0F, 0x29, 0x34, 0x24, 0x4C, 0x8B, 0xE1, 0x48, 0x8B, 0xDA, 0x49, 0x8B, 0xF8,
        0x48, 0xC7, 0xC5, 0x34, 0x12, 0, 0, 0x0F, 0x28, 0xF3,
        0xF3, 0x41, 0x0F, 0x10, 0x54, 0x24, 0x08,
        0x0F, 0x28, 0xC6, 0xF3, 0x0F, 0x58, 0xC2, 0x48, 0x3B, 0xDA, 0x75, 0x0E, 0x49, 0x3B, 0xF8, 0x75, 0x09, 0x48, 0x81, 0xFD, 0x34, 0x12, 0, 0, 0x74, 0x03,
        0x0F, 0x57, 0xC0,
        0x0F, 0x28, 0x34, 0x24, 0x48, 0x83, 0xC4, 0x18, 0x41, 0x5C, 0x5D, 0x5F, 0x5B, 0xC3});
    auto function = reinterpret_cast<float (*)(const float*, void*, void*, float)>(code);
    float values[3] = {1, 2, 10};
    int horse, victim;
    CHECK_NEAR(function(values, &horse, &victim, 0.7f), 10.7f);
    std::string error;
    CHECK(install(Abi::x64, reinterpret_cast<std::uintptr_t>(code) + 32, 7, halve, error));
    CHECK_NEAR(function(values, &horse, &victim, 0.7f), 10.35f);
    CHECK_NEAR(seen_keep, 0.7f);
    CHECK(seen.bx == reinterpret_cast<std::uint64_t>(&horse));
    CHECK(seen.di == reinterpret_cast<std::uint64_t>(&victim));
    CHECK(seen.bp == 0x1234);
    CHECK(seen.r12 == reinterpret_cast<std::uint64_t>(values));
}
#else
namespace {
int survivors_after_hook(Abi abi) {
    // mov ecx,[esp+4]; movups xmm0～7,[ecx+i*16]；插入点是 8 个 nop；movups [ecx+80h+i*16],xmm0～7；返回
    std::vector<int> code = {0x8B, 0x4C, 0x24, 0x04};
    for (int i = 0; i < 8; ++i) append(code, {0x0F, 0x10, 0x41 | i << 3, i * 16});
    std::size_t hook = code.size();
    append(code, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
    for (int i = 0; i < 8; ++i) append(code, {0x0F, 0x11, 0x81 | i << 3, 0x80 + i * 16, 0, 0, 0});
    append(code, {0xC3});
    std::uint8_t* at = page(code);
    std::string error;
    CHECK(install(abi, reinterpret_cast<std::uintptr_t>(at) + hook, 8, halve, error));
    Snapshot s = numbered();
    reinterpret_cast<void(__cdecl*)(Snapshot*)>(at)(&s);
    return survivors(s, 8);
}
}  // namespace

TEST(hook_preserves_the_other_xmm_registers) {
    CHECK(survivors_after_hook(Abi::x86_sse) == 7);  // xmm7 是系数
    CHECK(survivors_after_hook(Abi::x86_x87) == 8);
}

TEST(hook_changes_the_coefficient_in_xmm7) {
    // float __cdecl f(float* 数组, void* 坐骑, void* 受撞者, float 系数)，返回 系数 + 数组[1]
    // push ebp; mov ebp,esp; push esi; push edi; mov esi,[ebp+0C]; mov edi,[ebp+10]; movss xmm7,[ebp+14]
    // 插入点：mov eax,[ebp+08]; movss xmm5,[eax+4]
    // addss xmm7,xmm5; movss [ebp+14],xmm7; fld [ebp+14]; cmp esi,[ebp+0C]; je 跳过; fchs; 恢复并返回
    std::uint8_t* code = page({
        0x55, 0x8B, 0xEC, 0x56, 0x57, 0x8B, 0x75, 0x0C, 0x8B, 0x7D, 0x10, 0xF3, 0x0F, 0x10, 0x7D, 0x14,
        0x8B, 0x45, 0x08, 0xF3, 0x0F, 0x10, 0x68, 0x04,
        0xF3, 0x0F, 0x58, 0xFD, 0xF3, 0x0F, 0x11, 0x7D, 0x14, 0xD9, 0x45, 0x14, 0x3B, 0x75, 0x0C, 0x74, 0x02, 0xD9, 0xE0,
        0x5F, 0x5E, 0x5D, 0xC3});
    auto function = reinterpret_cast<float(__cdecl*)(const float*, void*, void*, float)>(code);
    float values[2] = {1, 10};
    int horse, victim;
    CHECK_NEAR(function(values, &horse, &victim, 0.7f), 10.7f);
    std::string error;
    CHECK(install(Abi::x86_sse, reinterpret_cast<std::uintptr_t>(code) + 16, 8, halve, error));
    CHECK_NEAR(function(values, &horse, &victim, 0.7f), 10.35f);
    CHECK_NEAR(seen_keep, 0.7f);
    CHECK(seen.si == reinterpret_cast<std::uint32_t>(&horse));
    CHECK(seen.di == reinterpret_cast<std::uint32_t>(&victim));
}

namespace {
void __cdecl halve_on_stack(const Registers& registers, float* keep) {
    halve(registers, keep);
    *reinterpret_cast<float*>(registers.sp() + 0x14) *= 0.5f;
}
}  // namespace

TEST(hook_keeps_the_x87_stack_and_finds_the_stack_pointer) {
    // float __cdecl f(float 系数)，返回 1 - 系数 + 2，其中 2 在插入点之前就压在 x87 栈上
    // push 2.0f; fld [esp]; add esp,4; sub esp,20h; fld [esp+24h]; fstp [esp+14h]
    // 插入点：fld [esp+14h]; fld1
    // fsubrp; faddp; add esp,20h; ret
    std::uint8_t* code = page({
        0x68, 0x00, 0x00, 0x00, 0x40, 0xD9, 0x04, 0x24, 0x83, 0xC4, 0x04, 0x83, 0xEC, 0x20, 0xD9, 0x44, 0x24, 0x24, 0xD9, 0x5C, 0x24, 0x14,
        0xD9, 0x44, 0x24, 0x14, 0xD9, 0xE8,
        0xDE, 0xE1, 0xDE, 0xC1, 0x83, 0xC4, 0x20, 0xC3});
    auto function = reinterpret_cast<float(__cdecl*)(float)>(code);
    CHECK_NEAR(function(0.7f), 2.3f);
    std::string error;
    CHECK(install(Abi::x86_x87, reinterpret_cast<std::uintptr_t>(code) + 22, 6, halve_on_stack, error));
    CHECK_NEAR(function(0.7f), 2.65f);
    CHECK_NEAR(function(0.7f), 2.65f);
}
#endif
