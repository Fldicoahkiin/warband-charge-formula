#include "hook.h"

#include <windows.h>

#include <cstring>
#include <initializer_list>

namespace charge {
namespace {

constexpr std::size_t kPageSize = 4096;

class Writer {
public:
    explicit Writer(std::uint8_t* at) : at_(at) {}
    void bytes(std::initializer_list<int> values) {
        for (int value : values) *at_++ = std::uint8_t(value);
    }
    template <class T>
    void value(T v) {
        std::memcpy(at_, &v, sizeof v);
        at_ += sizeof v;
    }
    void copy(const void* from, std::size_t size) {
        std::memcpy(at_, from, size);
        at_ += size;
    }
    // movaps [栈指针+offset+i*16],xmm(i)，load 为 true 时方向相反
    void xmm(int count, std::uint32_t offset, bool load) {
        for (int i = 0; i < count; ++i) {
            bytes({0x0F, load ? 0x28 : 0x29, 0x84 | i << 3, 0x24});
            value(offset + i * 16);
        }
    }
    std::uint8_t* at() const { return at_; }

private:
    std::uint8_t* at_;
};

// 5 字节的跳转只能到前后 2 GB，64 位下要在插入点附近找一页
std::uint8_t* allocate_near(std::uintptr_t hook) {
#ifdef _WIN64
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    std::uintptr_t step = info.dwAllocationGranularity, start = hook & ~(step - 1);
    for (std::uintptr_t distance = step; distance < 0x70000000; distance += step) {
        for (std::uintptr_t at : {start - distance, start + distance}) {
            if (void* page = VirtualAlloc(reinterpret_cast<void*>(at), kPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) return static_cast<std::uint8_t*>(page);
        }
    }
    return nullptr;
#else
    (void)hook;
    return static_cast<std::uint8_t*>(VirtualAlloc(nullptr, kPageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
#endif
}

#ifdef _WIN64
void write_thunk(Writer& w, Abi, Callback callback, const void* original, std::size_t covered, std::uintptr_t back) {
    // pushfq; push rax, rcx, rdx, rbx, rbp, rsi, rdi, r8～r15
    w.bytes({0x9C, 0x50, 0x51, 0x52, 0x53, 0x55, 0x56, 0x57});
    for (int r = 0; r < 8; ++r) w.bytes({0x41, 0x50 + r});
    // mov rbp,rsp; sub rsp,0xA0; and rsp,-16
    w.bytes({0x48, 0x8B, 0xEC, 0x48, 0x81, 0xEC, 0xA0, 0, 0, 0, 0x48, 0x83, 0xE4, 0xF0});
    w.xmm(6, 0x30, false);  // 其余 xmm 寄存器由被调用方保存
    // movss [rsp+20h],xmm6; mov rcx,rbp; lea rdx,[rsp+20h]; mov rax,callback; call rax; movss xmm6,[rsp+20h]
    w.bytes({0xF3, 0x0F, 0x11, 0x74, 0x24, 0x20, 0x48, 0x8B, 0xCD, 0x48, 0x8D, 0x54, 0x24, 0x20, 0x48, 0xB8});
    w.value(callback);
    w.bytes({0xFF, 0xD0, 0xF3, 0x0F, 0x10, 0x74, 0x24, 0x20});
    w.xmm(6, 0x30, true);
    // mov rsp,rbp; pop r15～r8, rdi, rsi, rbp, rbx, rdx, rcx, rax; popfq
    w.bytes({0x48, 0x8B, 0xE5});
    for (int r = 7; r >= 0; --r) w.bytes({0x41, 0x58 + r});
    w.bytes({0x5F, 0x5E, 0x5D, 0x5B, 0x5A, 0x59, 0x58, 0x9D});
    w.copy(original, covered);
    w.bytes({0xFF, 0x25, 0, 0, 0, 0});  // jmp [rip]
    w.value(back);
}
#else
void write_thunk(Writer& w, Abi abi, Callback callback, const void* original, std::size_t covered, std::uintptr_t back) {
    bool sse = abi == Abi::x86_sse;
    // pushfd; pushad; mov ebp,esp; sub esp,0xA0; and esp,-16
    w.bytes({0x9C, 0x60, 0x8B, 0xEC, 0x81, 0xEC, 0xA0, 0, 0, 0, 0x83, 0xE4, 0xF0});
    w.xmm(8, 0x10, false);
    if (sse) {
        // movss [esp+0Ch],xmm7; lea eax,[esp+0Ch]; push eax
        w.bytes({0xF3, 0x0F, 0x11, 0x7C, 0x24, 0x0C, 0x8D, 0x44, 0x24, 0x0C, 0x50});
    } else {
        w.bytes({0x6A, 0x00});  // push 0
    }
    // push ebp; mov eax,callback; call eax; add esp,8
    w.bytes({0x55, 0xB8});
    w.value(callback);
    w.bytes({0xFF, 0xD0, 0x83, 0xC4, 0x08});
    w.xmm(8, 0x10, true);
    if (sse) w.bytes({0xF3, 0x0F, 0x10, 0x7C, 0x24, 0x0C});  // movss xmm7,[esp+0Ch]
    w.bytes({0x8B, 0xE5, 0x61, 0x9D});                       // mov esp,ebp; popad; popfd
    w.copy(original, covered);
    w.bytes({0xE9});  // jmp back
    w.value(std::int32_t(back - (reinterpret_cast<std::uintptr_t>(w.at()) + 4)));
}
#endif

}  // namespace

bool install(Abi abi, std::uintptr_t hook, std::size_t covered, Callback callback, std::string& error) {
    auto* code = reinterpret_cast<std::uint8_t*>(hook);
    std::uint8_t* thunk = allocate_near(hook);
    if (!thunk) {
        error = "no memory near the hook point";
        return false;
    }
    Writer writer(thunk);
    write_thunk(writer, abi, callback, code, covered, hook + covered);
    DWORD old = 0;
    if (!VirtualProtect(thunk, kPageSize, PAGE_EXECUTE_READ, &old) || !VirtualProtect(code, covered, PAGE_EXECUTE_READWRITE, &old)) {
        error = "the code is write protected, error " + std::to_string(GetLastError());
        VirtualFree(thunk, 0, MEM_RELEASE);
        return false;
    }
    std::uint8_t patch[16];
    std::memset(patch, 0x90, sizeof patch);
    std::int32_t distance = std::int32_t(reinterpret_cast<std::uintptr_t>(thunk) - (hook + 5));
    patch[0] = 0xE9;
    std::memcpy(patch + 1, &distance, 4);
    std::memcpy(code, patch, covered);
    VirtualProtect(code, covered, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, covered);
    FlushInstructionCache(GetCurrentProcess(), thunk, kPageSize);
    return true;
}

}  // namespace charge
