#include "inputs.h"

#include <cmath>
#include <iterator>

namespace charge {
namespace {

double length(double x, double y) { return std::sqrt(x * x + y * y); }

constexpr Input kInputs[] = {
    // 坐骑面板上的冲撞
    {"charge", [](const Hit& h) { return double(h.charge); }},
    // 坐骑与受撞者的相对速度，水平方向，m/s。对方迎面跑来时更大，同向逃跑时更小
    {"speed", [](const Hit& h) { return length(h.horse_velocity[0] - h.victim_velocity[0], h.horse_velocity[1] - h.victim_velocity[1]); }},
    // 坐骑自己的速度，m/s
    {"horse_speed", [](const Hit& h) { return length(h.horse_velocity[0], h.horse_velocity[1]); }},
    // 受撞者自己的速度，m/s
    {"victim_speed", [](const Hit& h) { return length(h.victim_velocity[0], h.victim_velocity[1]); }},
    // 骑手的骑术等级
    {"riding", [](const Hit& h) { return double(h.riding); }},
    // 有骑手为 1，空马为 0
    {"has_rider", [](const Hit& h) { return h.has_rider ? 1.0 : 0.0; }},
    // 原版公式的结果
    {"vanilla", [](const Hit& h) { return double(h.vanilla); }},
};
static_assert(std::size(kInputs) <= kMaxInputs);

}  // namespace

std::span<const Input> inputs() { return kInputs; }

const std::string_view kOutputNames[kOutputCount] = {"keep", "rear"};

}  // namespace charge
