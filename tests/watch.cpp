// 从游戏外面记录每匹坐骑的速度变化，写成 CSV：当天的毫秒数、坐骑的地址、前进速度。用于没有脚本接口的原版，
// 由 watch_report.py 与插件日志对照。用法：进入有骑兵的战斗，再运行 watch <进程号> <秒数> <输出.csv>
// 只读取游戏的内存，不写入。
#include <windows.h>

#include <mmsystem.h>
#include <psapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "locate.h"

namespace {

HANDLE game;

template <class T>
bool read(std::uintptr_t address, T& value) {
    SIZE_T done = 0;
    return ReadProcessMemory(game, reinterpret_cast<const void*>(address), &value, sizeof value, &done) && done == sizeof value;
}

int milliseconds_of_day() {
    SYSTEMTIME now;
    GetLocalTime(&now);
    return ((now.wHour * 60 + now.wMinute) * 60 + now.wSecond) * 1000 + now.wMilliseconds;
}

}  // namespace

int main(int count, char** arguments) {
    if (count != 4) return std::puts("usage: watch <process id> <seconds> <output.csv>"), 2;
    game = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, std::strtoul(arguments[1], nullptr, 10));
    HMODULE module = nullptr;
    DWORD needed = 0;
    MODULEINFO info{};
    if (!game || !EnumProcessModules(game, &module, sizeof module, &needed) || !GetModuleInformation(game, module, &info, sizeof info)) return std::puts("cannot open the game"), 2;
    std::vector<std::uint8_t> image(info.SizeOfImage);
    for (std::size_t at = 0; at < image.size(); at += 4096) {
        SIZE_T done = 0;
        ReadProcessMemory(game, static_cast<std::uint8_t*>(info.lpBaseOfDll) + at, &image[at], 4096, &done);
    }
    // 插入点已经被插件改写，换回原来的指令才认得出来。只有原版需要这样观测
    charge::Target target;
    std::string error;
    auto base = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
    for (std::size_t at = 0x1000; at + 8 < image.size(); ++at) {
        if (std::memcmp(&image[at], "\xEB\x02\xDD\xD8\xE9", 5) == 0 && image[at + 9] == 0x90) std::memcpy(&image[at + 4], "\xD9\x44\x24\x14\xD9\xE8", 6);
    }
    if (!charge::locate({image.data(), image.size(), base}, target, error)) return std::printf("not supported: %s\n", error.c_str()), 2;

    std::FILE* out = std::fopen(arguments[3], "w");
    if (!out) return std::puts("cannot write the output"), 2;
    std::map<std::uintptr_t, float> last;
    ULONGLONG end = GetTickCount64() + std::strtoull(arguments[2], nullptr, 10) * 1000;
    timeBeginPeriod(1);
    while (GetTickCount64() < end) {
        std::uint32_t mission = 0, groups = 0;
        if (read(std::uintptr_t(target.mission), mission) && read(mission + target.agents, groups)) {
            for (int number = 0; number < 480; ++number) {
                std::uint32_t group = 0;
                int rider = -1;
                float speed = 0;
                if (!read(groups + number / 16 * 4, group) || !group) break;
                std::uintptr_t agent = group + number % 16 * target.agent_size;
                if (!read(agent + target.rider, rider) || rider < 0 || rider > 4096 || !read(agent + target.speed, speed)) continue;
                float& before = last[agent];
                if (speed == before) continue;
                before = speed;
                std::fprintf(out, "%d,%zX,%.4f\n", milliseconds_of_day(), std::size_t(agent), speed);
            }
        }
        Sleep(1);
    }
    std::fclose(out);
    return 0;
}
