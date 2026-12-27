// 用人工拼出的最小映像测试定位器：只含特征字节，地址和偏移由测试指定。
#include "locate.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"

using namespace charge;

namespace {

constexpr std::uint32_t kText = 0x1000, kData = 0x9000, kSize = 0xA000;

class Builder {
public:
    Builder() : bytes(kSize) {
        put<std::uint16_t>(0, 0x5A4D);
        put<std::uint32_t>(0x3C, 0x80);
        put<std::uint32_t>(0x80, 0x4550);
        put<std::uint16_t>(0x84, 0x8664);
        put<std::uint16_t>(0x86, 1);
        put<std::uint16_t>(0x94, 0xF0);
        std::size_t section = 0x80 + 24 + 0xF0;
        put<std::uint32_t>(section + 8, kData - kText);
        put<std::uint32_t>(section + 12, kText);
        put<float>(kData + 0x00, 0.014f);
        put<float>(kData + 0x04, 0.25f);
        put<float>(kData + 0x08, 0.7f);
    }

    template <class T>
    void put(std::size_t at, T value) {
        std::memcpy(&bytes[at], &value, sizeof value);
    }

    // 十六进制文本；=xxxx 写入 4 字节常数，@xxxx 写入到该 rva 的相对位移，后面可跟 +n 表示指令还剩 n 字节
    void code(std::size_t at, const char* text) {
        while (*text) {
            if (*text == ' ') {
                ++text;
            } else if (*text == '=' || *text == '@') {
                bool relative = *text == '@';
                char* end;
                std::uint32_t value = std::uint32_t(std::strtoul(text + 1, &end, 16));
                std::uint32_t tail = *end == '+' ? std::uint32_t(std::strtoul(end + 1, &end, 16)) : 0;
                put<std::uint32_t>(at, relative ? value - std::uint32_t(at + 4 + tail) : value);
                at += 4;
                text = end;
            } else {
                char pair[3] = {text[0], text[1], 0};
                bytes[at++] = std::uint8_t(std::strtoul(pair, nullptr, 16));
                text += 2;
            }
        }
    }

    bool locate(Target& target, std::string& error) const { return charge::locate({bytes.data(), bytes.size(), 0x140000000}, target, error); }

    std::vector<std::uint8_t> bytes;
};

constexpr const char* kHead =
    "48 8D 8B =2CC E8 @8000 66 0F 6E F0 0F 5B F6 F3 0F 59 35 @9000 F3 0F 58 35 @9004 40 84 F6 74 65 "
    "8B 8B =114 8B C1 C1 F8 04 4C 63 C8 48 8B 05 @9100 4C 8B 40 28 8B C1 83 E0 0F 48 69 C0 =9640 4B 03 04 C8 "
    "41 B1 01 41 B8 =18 8B 90 =2C8 48 8B 0D @9108 E8 @8100";
constexpr const char* kJoin = "44 0F 2F E6 76 06 41 0F 28 F4 EB 10 F3 0F 10 05 @9008 0F 2F F0 76 03 0F 28 F0 F3 41 0F 10 54 24 08";

Builder supported() {
    Builder b;
    b.code(0x2000, kHead);
    b.code(0x2090, kJoin);
    b.code(0x2200, "48 8B 85 =150 C6 00 00 F3 0F 10 83");
    b.code(0x2300, "F3 0F 10 BB =2F0 0F 2F 3D @9110 0F 86");
    b.code(0x2400, "83 F8 FF 74 10 83 3D @9114+1 00 74");
    b.code(0x2500, "E8 @8000 83 C0 05 66 0F 6E D8 0F 5B DB 0F 28 D5 F3 0F 59 93 =9248 0F 28 C4 F3 0F 59 83 =9244");
    return b;
}

std::string error_of(const Builder& b) {
    Target target;
    std::string error;
    CHECK(!b.locate(target, error));
    return error;
}

}  // namespace

TEST(locate_reads_addresses_and_offsets_from_the_code) {
    Target t;
    std::string error;
    CHECK(supported().locate(t, error));
    CHECK(t.abi == Abi::x64);
    CHECK(t.hook == 0x1400020AC);
    CHECK(t.covered == 7);
    CHECK(t.get_charge == 0x140008000);
    CHECK(t.get_skill == 0x140008100);
    CHECK(t.mission == 0x140009100);
    CHECK(t.game == 0x140009108);
    CHECK(t.bump_speed == 0x140009110);
    CHECK(t.game_type == 0x140009114);
    CHECK(t.horse_item == 0x2CC);
    CHECK(t.rider == 0x114);
    CHECK(t.troop == 0x2C8);
    CHECK(t.speed == 0x2F0);
    CHECK(t.velocity == 0x9244);
    CHECK(t.agent_size == 0x9640);
    CHECK(t.agents == 0x28);
    CHECK(t.rear == 0x150);
}

TEST(locate_accepts_programs_that_pass_no_game_object) {
    Builder b = supported();
    std::string head = kHead;
    head.erase(head.find(" 48 8B 0D @9108"), 15);
    for (int i = 0; i < 0x90; ++i) b.bytes[0x2000 + i] = 0;
    b.code(0x2000, head.c_str());
    Target t;
    std::string error;
    CHECK(b.locate(t, error));
    CHECK(t.game == 0);
    CHECK(t.get_skill == 0x140008100);
}

TEST(locate_rejects_a_program_without_the_formula) {
    CHECK(error_of(Builder()) == "the slowdown formula was not found");
}

TEST(locate_rejects_changed_constants) {
    Builder b = supported();
    b.put<float>(kData, 0.02f);
    CHECK(error_of(b) == "the slowdown formula was not found");
    b = supported();
    b.put<float>(kData + 8, 0.9f);
    CHECK(error_of(b) == "the clamp to 0.7 was not found");
}

TEST(locate_rejects_two_candidates) {
    Builder b = supported();
    b.code(0x4000, kHead);
    CHECK(error_of(b) == "the slowdown formula was not found");
}

TEST(locate_rejects_a_program_that_is_already_hooked) {
    Builder b = supported();
    b.code(0x20AC, "E9 00 00 00 00 90 90");
    CHECK(error_of(b) == "the clamp to 0.7 was not found");
}

TEST(locate_rejects_offsets_outside_the_agent) {
    Builder b = supported();
    b.code(0x2300, "F3 0F 10 BB =FFFF0 0F 2F 3D @9110 0F 86");
    CHECK(error_of(b) == "a field offset is outside the agent");
}

TEST(locate_rejects_files_that_are_not_programs) {
    Builder b;
    b.put<std::uint16_t>(0, 0);
    CHECK(error_of(b) == "not a PE image");
    b = supported();
    b.put<std::uint32_t>(0x3C, 0xFFFFFFF0);
    CHECK(error_of(b) == "not a PE image");
}
