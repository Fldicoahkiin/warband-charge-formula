// 命令行：对着磁盘上的 exe 运行定位器，查看某个游戏版本是否受支持。
// 用法：locate <exe>...    全部找到返回 0
#include "../src/locate.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

// 把文件按各节的虚拟地址展开，和程序加载后的样子一致
static bool load(const char* path, std::vector<std::uint8_t>& image, std::uint64_t& base) {
    std::ifstream file(path, std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(file)), {});
    auto u16 = [&](std::size_t at) { std::uint16_t v = 0; if (raw.size() >= 2 && at <= raw.size() - 2) std::memcpy(&v, &raw[at], 2); return v; };
    auto u32 = [&](std::size_t at) { std::uint32_t v = 0; if (raw.size() >= 4 && at <= raw.size() - 4) std::memcpy(&v, &raw[at], 4); return v; };
    std::size_t pe = u32(0x3C), optional = pe + 24;
    if (u16(0) != 0x5A4D || u32(pe) != 0x4550) return false;
    bool is_x64 = u16(pe + 4) == 0x8664;
    base = is_x64 ? u32(optional + 24) | std::uint64_t(u32(optional + 28)) << 32 : u32(optional + 28);
    image.assign(u32(optional + 56), 0);
    std::size_t headers = u32(optional + 60);
    if (headers > raw.size() || headers > image.size()) return false;
    std::memcpy(image.data(), raw.data(), headers);
    for (std::size_t i = 0, at = optional + u16(pe + 20); i < u16(pe + 6); ++i, at += 40) {
        std::size_t rva = u32(at + 12), size = u32(at + 16), offset = u32(at + 20);
        bool fits = rva <= image.size() && size <= image.size() - rva && offset <= raw.size() && size <= raw.size() - offset;
        if (fits && size) std::memcpy(&image[rva], &raw[offset], size);
    }
    return true;
}

int main(int count, char** paths) {
    if (count < 2) return std::puts("usage: locate <exe>..."), 2;
    int failures = 0;
    for (int i = 1; i < count; ++i) {
        std::vector<std::uint8_t> bytes;
        std::uint64_t base = 0;
        charge::Target t;
        std::string error = "cannot read the file";
        if (!load(paths[i], bytes, base) || !charge::locate({bytes.data(), bytes.size(), base}, t, error)) {
            std::printf("FAIL %s: %s\n", paths[i], error.c_str());
            ++failures;
            continue;
        }
        std::printf("OK   %s\n     %s hook %llx+%zu charge %llx skill %llx game %llx mission %llx+%x type %llx bump %llx%s\n"
                    "     agent: size %x item %x rider %x troop %x speed %x velocity %x; stack: rear %x victim %x keep %x\n",
                    paths[i], charge::name(t.abi), (unsigned long long)t.hook, t.covered, (unsigned long long)t.get_charge,
                    (unsigned long long)t.get_skill, (unsigned long long)t.game, (unsigned long long)t.mission, t.agents,
                    (unsigned long long)t.game_type, (unsigned long long)t.bump_speed, t.bump_speed_is_double ? " (double)" : "",
                    t.agent_size, t.horse_item, t.rider, t.troop, t.speed, t.velocity, t.rear, t.victim, t.keep);
    }
    return failures ? 1 : 0;
}
