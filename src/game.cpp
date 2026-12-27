#include "game.h"

#include <cstring>

namespace charge {
namespace {

constexpr int kRidingSkill = 24;
// 速度向量后面紧跟着引擎平滑过的速度，约为最近 0.2 秒的平均，各版本都是如此
constexpr std::uint32_t kSmoothVelocity = 16;

template <class T>
T field(const void* object, std::intptr_t offset) {
    T value;
    std::memcpy(&value, static_cast<const std::uint8_t*>(object) + offset, sizeof value);
    return value;
}

template <class T>
T variable(std::uint64_t address) {
    return field<T>(reinterpret_cast<const void*>(std::uintptr_t(address)), 0);
}

template <class F>
F* function(std::uint64_t address) {
    return reinterpret_cast<F*>(std::uintptr_t(address));
}

const std::uint8_t* agent(const Target& t, int number) {
    auto* groups = field<const std::uint8_t* const*>(variable<const void*>(t.mission), t.agents);
    return groups[number >> 4] + std::size_t(number & 15) * t.agent_size;
}

// 32 位的成员函数把对象放在 ecx；__fastcall 的第二个参数占住 edx，其余从右到左压栈，和 thiscall 一致。
int riding_skill(const Target& t, const std::uint8_t* rider) {
    void* game = t.game ? variable<void*>(t.game) : nullptr;
    int troop = field<int>(rider, t.troop);
#ifdef _WIN64
    return function<int(void*, int, int, bool)>(t.get_skill)(game, troop, kRidingSkill, true);
#else
    if (t.abi == Abi::x86_sse) return function<int __fastcall(void*, int, int, int, int)>(t.get_skill)(game, 0, troop, kRidingSkill, 1);
    int skill = kRidingSkill;
    return function<int __fastcall(void*, int, const int*, const int*, int)>(t.get_skill)(game, 0, &troop, &skill, 1);
#endif
}

}  // namespace

bool read_contact(const Target& t, const Registers& r, float* keep, Contact& contact) {
    if (variable<int>(t.game_type) != 0) return false;

    const void *horse, *victim, *frame;
#ifdef _WIN64
    horse = reinterpret_cast<const void*>(r.bx);
    victim = reinterpret_cast<const void*>(r.di);
    frame = reinterpret_cast<const void*>(r.bp);
#else
    horse = reinterpret_cast<const void*>(r.si);
    if (t.abi == Abi::x86_sse) {
        victim = reinterpret_cast<const void*>(r.di);
        frame = reinterpret_cast<const void*>(r.bp);
    } else {
        frame = reinterpret_cast<const void*>(r.sp());
        victim = field<const void*>(frame, t.victim);
        keep = reinterpret_cast<float*>(r.sp() + t.keep);
    }
#endif

    double bump = t.bump_speed_is_double ? variable<double>(t.bump_speed) : variable<float>(t.bump_speed);
    if (!(field<float>(horse, t.speed) > bump)) return false;

    Hit& hit = contact.hit;
    hit.charge = function<int __fastcall(const void*)>(t.get_charge)(static_cast<const std::uint8_t*>(horse) + t.horse_item);
    int rider = field<int>(horse, t.rider);
    hit.has_rider = rider >= 0;
    hit.riding = hit.has_rider ? riding_skill(t, agent(t, rider)) : 0;
    std::memcpy(hit.horse_velocity, static_cast<const std::uint8_t*>(horse) + t.velocity, sizeof hit.horse_velocity);
    // 相撞的这一帧，受撞者往往已经被坐骑挡住，瞬时速度接近 0，要用平滑过的
    std::memcpy(hit.victim_velocity, static_cast<const std::uint8_t*>(victim) + t.velocity + kSmoothVelocity, sizeof hit.victim_velocity);
    hit.vanilla = *keep;
    contact.horse = reinterpret_cast<std::uintptr_t>(horse);
    contact.keep = keep;
    contact.rear = field<std::uint8_t*>(frame, t.rear);
    return true;
}

}  // namespace charge
