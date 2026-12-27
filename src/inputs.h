// 公式能用的输入变量。加变量只需在 inputs.cpp 的表里加一行。
#pragma once
#include <span>
#include <string_view>

namespace charge {

// 一次撞击。游戏结构体的读取都在 game.cpp 里，这里只有数值。
struct Hit {
    int charge = 0;  // 坐骑面板的冲撞，含前缀（重型、健壮等）的加成
    int riding = 0;  // 骑手的骑术，没有骑手时为 0
    bool has_rider = false;
    float horse_velocity[3]{};   // m/s
    float victim_velocity[3]{};  // m/s，撞前约 0.2 秒的平均
    float vanilla = 0;           // 引擎自己算出的保留比例
};

struct Input {
    std::string_view name;
    double (*value)(const Hit& hit);
};
std::span<const Input> inputs();
inline constexpr std::size_t kMaxInputs = 32;

// 公式能给出的结果，顺序与 Output 一致。
enum Output { kKeep, kRear, kOutputCount };
extern const std::string_view kOutputNames[kOutputCount];

}  // namespace charge
