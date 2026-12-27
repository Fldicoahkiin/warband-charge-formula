// 在游戏程序的机器码里找到减速公式，并从指令的操作数里取出函数地址和字段偏移。
// 不使用任何版本的固定地址；找不到或找到不止一处都算失败。不依赖 Windows，可以对着磁盘上的 exe 测试。
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace charge {

// 已按虚拟地址展开的 PE 映像。base 是代码里绝对地址所对应的基址。
struct Image {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::uint64_t base = 0;
};

enum class Abi {
    x64,      // WSE2 64 位
    x86_sse,  // WSE2 32 位
    x86_x87,  // 原版 1.174
};
const char* name(Abi abi);

struct Target {
    Abi abi{};
    // 插入点：系数算完、即将使用的那条指令，以及要搬走的整条指令的总长
    std::uint64_t hook = 0;
    std::size_t covered = 0;

    std::uint64_t get_charge = 0;  // 取坐骑的冲撞值，参数是坐骑的物品
    std::uint64_t get_skill = 0;   // 取兵种的技能等级
    std::uint64_t game = 0;        // 保存游戏对象指针的变量，0 表示 get_skill 不需要它
    std::uint64_t mission = 0;     // 保存任务对象指针的变量
    std::uint64_t game_type = 0;   // 0 单机，其余为联机
    std::uint64_t bump_speed = 0;  // 超过这个速度才算撞击
    bool bump_speed_is_double = false;

    // 人马结构体里的偏移
    std::uint32_t horse_item = 0;
    std::uint32_t rider = 0;
    std::uint32_t troop = 0;
    std::uint32_t speed = 0;     // 前进速度，m/s
    std::uint32_t velocity = 0;  // 速度向量，m/s
    std::uint32_t agent_size = 0;
    std::uint32_t agents = 0;  // 任务对象里人马数组的偏移，每 16 个一组

    // 插入点处的栈：是否允许人立急停的标志，它的指针离 rbp、ebp（原版为 esp）多远
    std::int32_t rear = 0;
    // 只用于原版：受撞者的指针和系数离 esp 多远
    std::int32_t victim = 0;
    std::int32_t keep = 0;
};

// 失败时返回 false，error 说明缺了哪一处。
bool locate(const Image& image, Target& target, std::string& error);

}  // namespace charge
