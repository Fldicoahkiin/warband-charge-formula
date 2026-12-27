#include "locate.h"

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace charge {
namespace {

// 引擎的减速公式：clamp(0.25 + 0.014 * 冲撞 + 0.014 * 骑术, 0, 0.7)
constexpr double kPerPoint = 0.014, kBase = 0.25, kLimit = 0.7;
constexpr int kRidingSkill = 24;

template <class T>
T read(const std::uint8_t* at) {
    T value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

// 特征码：十六进制字节；?? 为任意字节；[ 开始一个 4 字节的捕获，写作 [4]；<1> 捕获 1 字节。
class Pattern {
public:
    explicit Pattern(const char* text) {
        for (; *text; ++text) {
            if (*text == ' ') continue;
            if (*text == '[' || *text == '<') {
                int size = text[1] - '0';
                captures_.push_back({int(bytes_.size()), size});
                bytes_.insert(bytes_.end(), size, -1);
                text += 2;
            } else if (*text == '?') {
                bytes_.push_back(-1);
                ++text;
            } else {
                bytes_.push_back(digit(text[0]) * 16 + digit(text[1]));
                ++text;
            }
        }
    }

    std::size_t size() const { return bytes_.size(); }
    const std::uint8_t* capture(const std::uint8_t* match, int index) const { return match + captures_[index].at; }

    bool matches(const std::uint8_t* at) const {
        for (std::size_t i = 0; i < bytes_.size(); ++i) {
            if (bytes_[i] >= 0 && at[i] != bytes_[i]) return false;
        }
        return true;
    }

private:
    struct Capture {
        int at, size;
    };
    static int digit(char c) { return c <= '9' ? c - '0' : c - 'A' + 10; }
    std::vector<int> bytes_;
    std::vector<Capture> captures_;
};

struct Section {
    const std::uint8_t *begin = nullptr, *end = nullptr;
};

class Locator {
public:
    Locator(const Image& image, Target& target, std::string& error) : image_(image), out_(target), error_(error) {}

    bool run() {
        if (!read_headers()) return fail("not a PE image");
        if (is_x64_) return run_x64();
        // 找到了 sse 的公式开头，就按 sse 的结果报告，不再尝试 x87
        return run_x86_sse() || (out_.horse_item == 0 && run_x86_x87());
    }

private:
    bool fail(const char* what) {
        error_ = what;
        return false;
    }

    bool read_headers() {
        const std::uint8_t* d = image_.data;
        if (image_.size < 0x400 || d[0] != 'M' || d[1] != 'Z') return false;
        std::uint32_t pe = read<std::uint32_t>(d + 0x3C);
        if (pe > image_.size - 0x200 || read<std::uint32_t>(d + pe) != 0x4550) return false;
        is_x64_ = read<std::uint16_t>(d + pe + 4) == 0x8664;
        const std::uint8_t* section = d + pe + 24 + read<std::uint16_t>(d + pe + 20);  // 第一节是代码
        if (section + 40 > d + image_.size) return false;
        std::uint32_t size = read<std::uint32_t>(section + 8), rva = read<std::uint32_t>(section + 12);
        if (rva >= image_.size || size > image_.size - rva) return false;
        text_ = {d + rva, d + rva + size};
        return true;
    }

    std::uint64_t address(const std::uint8_t* at) const { return image_.base + std::uint64_t(at - image_.data); }
    const std::uint8_t* pointer(std::uint64_t address) const {
        std::uint64_t rva = address - image_.base;
        return rva < image_.size - 8 ? image_.data + rva : nullptr;
    }
    // 相对寻址：4 字节位移从它后面 tail 个字节处算起
    std::uint64_t relative(const std::uint8_t* at, int tail = 0) const { return address(at) + 4 + tail + std::int64_t(read<std::int32_t>(at)); }
    static std::uint64_t absolute(const std::uint8_t* at) { return read<std::uint32_t>(at); }

    template <class T>
    bool holds(std::uint64_t address, double expected) const {
        const std::uint8_t* at = pointer(address);
        return at && std::fabs(double(read<T>(at)) - expected) < 1e-6;
    }

    // [begin, end) 里恰好一处匹配、且通过 check 时返回它。
    template <class Check>
    const std::uint8_t* only(const Pattern& pattern, Section in, Check check) const {
        const std::uint8_t* found = nullptr;
        if (in.begin < text_.begin) in.begin = text_.begin;
        if (in.end > text_.end) in.end = text_.end;
        for (const std::uint8_t* at = in.begin; at + pattern.size() <= in.end; ++at) {
            if (!pattern.matches(at) || !check(at)) continue;
            if (found) return nullptr;
            found = at;
        }
        return found;
    }
    const std::uint8_t* only(const Pattern& pattern, Section in) const {
        return only(pattern, in, [](const std::uint8_t*) { return true; });
    }

    // 同一个函数里、公式之后的部分
    Section after(const std::uint8_t* at) const { return {at, at + 0x1200}; }

    bool run_x64() {
        // lea rcx,[rbx+物品]; call 取冲撞; ...*0.014+0.25; 有骑手时加上 骑术*0.014
        static const Pattern head(
            "48 8D 8B [4] E8 [4] 66 0F 6E F0 0F 5B F6 F3 0F 59 35 [4] F3 0F 58 35 [4] 40 84 F6 74 ?? "
            "8B 8B [4] 8B C1 C1 F8 04 4C 63 C8 48 8B 05 [4] 4C 8B 40 <1> 8B C1 83 E0 0F 48 69 C0 [4] 4B 03 04 C8 "
            "41 B1 01 41 B8 [4] 8B 90 [4]");
        const std::uint8_t* h = only(head, text_, [&](const std::uint8_t* m) {
            return holds<float>(relative(head.capture(m, 2)), kPerPoint) && holds<float>(relative(head.capture(m, 3)), kBase) &&
                   read<int>(head.capture(m, 8)) == kRidingSkill;
        });
        if (!h) return fail("the slowdown formula was not found");
        out_.abi = Abi::x64;
        out_.horse_item = read<std::uint32_t>(head.capture(h, 0));
        out_.get_charge = relative(head.capture(h, 1));
        out_.rider = read<std::uint32_t>(head.capture(h, 4));
        out_.mission = relative(head.capture(h, 5));
        out_.agents = *head.capture(h, 6);
        out_.agent_size = read<std::uint32_t>(head.capture(h, 7));
        out_.troop = read<std::uint32_t>(head.capture(h, 9));

        // 1.1.5.7 起，调用技能函数前多一句 mov rcx,[游戏对象]
        static const Pattern skill_with_game("48 8B 0D [4] E8 [4]"), skill("E8 [4]");
        const std::uint8_t* s = h + head.size();
        if (skill_with_game.matches(s)) {
            out_.game = relative(skill_with_game.capture(s, 0));
            out_.get_skill = relative(skill_with_game.capture(s, 1));
        } else if (skill.matches(s)) {
            out_.get_skill = relative(skill.capture(s, 0));
        } else {
            return fail("the riding skill was not found");
        }

        // 钳制到 0～0.7 之后三条路汇合：movss xmm?,[r12+8]
        static const Pattern join("44 0F 2F E6 76 06 41 0F 28 F4 EB 10 F3 0F 10 05 [4] 0F 2F F0 76 03 0F 28 F0 F3 41 0F 10 ?? 24 08");
        const std::uint8_t* j = only(join, {h, h + 0x100});
        if (!j || !holds<float>(relative(join.capture(j, 0)), kLimit)) return fail("the clamp to 0.7 was not found");
        out_.covered = 7;
        out_.hook = address(j + join.size() - out_.covered);

        static const Pattern rear("48 8B 85 [4] C6 00 00 F3 0F 10 83");
        static const Pattern gate("F3 0F 10 BB [4] 0F 2F 3D [4] 0F 86");
        static const Pattern type("83 F8 FF 74 ?? 83 3D [4] 00 74");
        static const Pattern damage("E8 [4] 83 C0 05 66 0F 6E D8 0F 5B DB 0F 28 D5 F3 0F 59 93 ?? ?? ?? ?? 0F 28 C4 F3 0F 59 83 [4]");
        const std::uint8_t *r = only(rear, after(j)), *g = only(gate, after(j)), *t = only(type, after(j)), *d = only(damage, after(j));
        if (!r) return fail("the rearing flag was not found");
        if (!g) return fail("the bump speed was not found");
        if (!t) return fail("the game type was not found");
        if (!d || relative(damage.capture(d, 0)) != out_.get_charge) return fail("the charge damage formula was not found");
        out_.rear = read<std::int32_t>(rear.capture(r, 0));
        out_.speed = read<std::uint32_t>(gate.capture(g, 0));
        out_.bump_speed = relative(gate.capture(g, 1));
        out_.game_type = relative(type.capture(t, 0), 1);
        out_.velocity = read<std::uint32_t>(damage.capture(d, 1));
        return check();
    }

    bool run_x86_sse() {
        static const Pattern head(
            "8D 8E [4] E8 [4] 80 7D ?? 00 66 0F 6E F8 0F 5B FF F3 0F 59 3D [4] F3 0F 58 3D [4] F3 0F 11 7D ?? 74 ?? "
            "6A 01 6A 18 8B CE E8 [4] 8B 80 [4]");
        const std::uint8_t* h = only(head, text_, [&](const std::uint8_t* m) {
            return holds<float>(absolute(head.capture(m, 2)), kPerPoint) && holds<float>(absolute(head.capture(m, 3)), kBase);
        });
        if (!h) return fail("the slowdown formula was not found");
        out_.abi = Abi::x86_sse;
        out_.horse_item = read<std::uint32_t>(head.capture(h, 0));
        out_.get_charge = relative(head.capture(h, 1));
        out_.troop = read<std::uint32_t>(head.capture(h, 5));

        // 1.1.5.7 起，调用技能函数前多一句 mov ecx,[游戏对象]
        static const Pattern skill_with_game("8B 0D [4] 50 E8 [4]"), skill("50 E8 [4]");
        const std::uint8_t* s = h + head.size();
        if (skill_with_game.matches(s)) {
            out_.game = absolute(skill_with_game.capture(s, 0));
            out_.get_skill = relative(skill_with_game.capture(s, 1));
        } else if (skill.matches(s)) {
            out_.get_skill = relative(skill.capture(s, 0));
        } else {
            return fail("the riding skill was not found");
        }

        // 取骑手的函数体：mov eax,[ecx+骑手编号]; 在人马数组里取第 n 个
        static const Pattern rider("8B 81 [4] 8B 0D [4] 8B D0 8B 49 <1> 83 E0 0F 69 C0 [4] C1 FA 04 03 04 91 C3");
        const std::uint8_t* f = pointer(relative(head.capture(h, 4)));
        if (!f || f < text_.begin || f + rider.size() > text_.end || !rider.matches(f)) return fail("the rider lookup was not found");
        out_.rider = read<std::uint32_t>(rider.capture(f, 0));
        out_.mission = absolute(rider.capture(f, 1));
        out_.agents = *rider.capture(f, 2);
        out_.agent_size = read<std::uint32_t>(rider.capture(f, 3));

        // 汇合点：mov eax,[ebp+0C]; movss xmm5,[ebp+?]，后一条是 5 或 8 字节
        static const Pattern join("0F 2F D7 76 05 0F 28 FA EB 10 F3 0F 10 05 [4] 0F 2F F8 76 03 0F 28 F8 8B 45 0C F3 0F 10 <1>");
        const std::uint8_t* j = only(join, {h, h + 0x100});
        if (!j || !holds<float>(absolute(join.capture(j, 0)), kLimit)) return fail("the clamp to 0.7 was not found");
        std::uint8_t mode = *join.capture(j, 1) & 0xC7;
        if (mode != 0x45 && mode != 0x85) return fail("the hook point has an unexpected instruction");
        out_.covered = 3 + (mode == 0x45 ? 5 : 8);
        out_.hook = address(j + join.size() - 7);

        static const Pattern rear("8B 45 <1> F3 0F 10 1D ?? ?? ?? ?? C6 00 00");
        static const Pattern gate("F3 0F 10 AE [4] 0F 2F 2D [4] 0F 86");
        static const Pattern type("83 F8 FF 74 ?? 83 3D [4] 00");
        static const Pattern damage("E8 [4] F3 0F 10 8E ?? ?? ?? ?? F3 0F 59 9E [4] F3 0F 59 C8");
        const std::uint8_t *r = only(rear, after(j)), *g = only(gate, after(j)), *t = only(type, after(j)), *d = only(damage, after(j));
        if (!r) return fail("the rearing flag was not found");
        if (!g) return fail("the bump speed was not found");
        if (!t) return fail("the game type was not found");
        if (!d || relative(damage.capture(d, 0)) != out_.get_charge) return fail("the charge damage formula was not found");
        out_.rear = std::int8_t(*rear.capture(r, 0));
        out_.speed = read<std::uint32_t>(gate.capture(g, 0));
        out_.bump_speed = absolute(gate.capture(g, 1));
        out_.game_type = absolute(type.capture(t, 0));
        out_.velocity = read<std::uint32_t>(damage.capture(d, 1));
        return check();
    }

    bool run_x86_x87() {
        static const Pattern head(
            "8D 8E [4] E8 [4] 8B BE [4] 8B 1D [4] 89 44 24 ?? DB 44 24 ?? 57 8D 4B 04 DC 0D [4] DC 05 [4] D9 5C 24 ?? "
            "E8 ?? ?? ?? ?? 85 C0 74 ?? 8B 4B <1> 8B C7 83 E7 0F 69 FF [4] C1 E8 04 03 3C 81 8B 0D [4] "
            "6A 01 8D 54 24 ?? 52 81 C7 [4] 57 C7 44 24 ?? [4] E8 [4]");
        const std::uint8_t* h = only(head, text_, [&](const std::uint8_t* m) {
            return holds<double>(absolute(head.capture(m, 4)), kPerPoint) && holds<double>(absolute(head.capture(m, 5)), kBase) &&
                   read<int>(head.capture(m, 10)) == kRidingSkill;
        });
        if (!h) return fail("the slowdown formula was not found");
        out_.abi = Abi::x86_x87;
        out_.horse_item = read<std::uint32_t>(head.capture(h, 0));
        out_.get_charge = relative(head.capture(h, 1));
        out_.rider = read<std::uint32_t>(head.capture(h, 2));
        out_.mission = absolute(head.capture(h, 3));
        out_.agents = *head.capture(h, 6);
        out_.agent_size = read<std::uint32_t>(head.capture(h, 7));
        out_.game = absolute(head.capture(h, 8));
        out_.troop = read<std::uint32_t>(head.capture(h, 9));
        out_.get_skill = relative(head.capture(h, 11));

        // 汇合点：fld [esp+系数]; fld1
        static const Pattern join("D9 05 [4] D8 D1 DF E0 DD D9 F6 C4 05 7A 06 D9 5C 24 ?? EB 02 DD D8 D9 44 24 <1> D9 E8");
        const std::uint8_t* j = only(join, {h, h + 0x100});
        if (!j || !holds<float>(absolute(join.capture(j, 0)), kLimit)) return fail("the clamp to 0.7 was not found");
        out_.covered = 6;
        out_.hook = address(j + join.size() - out_.covered);
        out_.keep = *join.capture(j, 1);

        static const Pattern rear("8B 8C 24 [4] DD 05 ?? ?? ?? ?? 88 01");
        static const Pattern gate("D9 86 [4] DC 1D [4] DF E0 F6 C4 41 0F 85 ?? ?? ?? ?? 8B 5C 24 <1> 83 7B 28 00");
        static const Pattern damage("83 3D [4] 01 0F 84 ?? ?? ?? ?? 8D 8C 24 ?? ?? ?? ?? E8 ?? ?? ?? ?? D9 44 24 ?? D9 E0 8D 84 24 ?? ?? ?? ?? D9 9C 24 ?? ?? ?? ?? 50 D9 44 24 ?? 8D 8E [4]");
        const std::uint8_t *r = only(rear, {h - 0x400, h}), *g = only(gate, after(j)), *d = only(damage, after(j));
        if (!r) return fail("the rearing flag was not found");
        if (!g) return fail("the bump speed was not found");
        if (!d) return fail("the charge damage formula was not found");
        out_.rear = read<std::int32_t>(rear.capture(r, 0));
        out_.speed = read<std::uint32_t>(gate.capture(g, 0));
        out_.bump_speed = absolute(gate.capture(g, 1));
        out_.bump_speed_is_double = true;
        out_.victim = *gate.capture(g, 2);
        out_.game_type = absolute(damage.capture(d, 0));
        out_.velocity = read<std::uint32_t>(damage.capture(d, 1));
        return check();
    }

    // 取到的数字再过一遍常识，防止碰巧匹配
    bool check() {
        for (std::uint64_t address : {out_.get_charge, out_.get_skill, out_.hook}) {
            const std::uint8_t* at = pointer(address);
            if (!at || at < text_.begin || at >= text_.end) return fail("a function address is outside the code");
        }
        for (std::uint64_t address : {out_.mission, out_.game_type, out_.bump_speed}) {
            if (!pointer(address)) return fail("a variable address is outside the program");
        }
        if (out_.game && !pointer(out_.game)) return fail("a variable address is outside the program");
        for (std::uint32_t offset : {out_.horse_item, out_.rider, out_.troop, out_.speed, out_.velocity}) {
            if (offset < 0x10 || offset % 4 || offset + 32 > out_.agent_size) return fail("a field offset is outside the agent");
        }
        if (out_.agents == 0 || out_.rear <= 0 || out_.rear > 0x1000 || out_.victim < 0 || out_.keep < 0) return fail("a stack offset is out of range");
        return true;
    }

    const Image& image_;
    Target& out_;
    std::string& error_;
    Section text_;
    bool is_x64_ = false;
};

}  // namespace

const char* name(Abi abi) {
    switch (abi) {
        case Abi::x64: return "x64";
        case Abi::x86_sse: return "x86 sse";
        case Abi::x86_x87: return "x86 x87";
    }
    return "?";
}

bool locate(const Image& image, Target& target, std::string& error) {
    Target found;
    if (!Locator(image, found, error).run()) return false;
    target = found;
    error.clear();
    return true;
}

}  // namespace charge
