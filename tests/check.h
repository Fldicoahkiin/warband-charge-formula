// 够用的测试框架：TEST 登记一个用例，CHECK 失败时打印位置并让整个程序返回 1。
#pragma once
#include <cstdio>
#include <vector>

struct Test {
    const char* name;
    void (*run)();
};
inline std::vector<Test>& tests() {
    static std::vector<Test> all;
    return all;
}
inline int failures = 0;

#define TEST(name)                                                          \
    static void name();                                                     \
    static const int name##_added = (tests().push_back({#name, name}), 0); \
    static void name()
#define CHECK(condition) ((condition) ? void() : (++failures, void(std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition))))
#define CHECK_NEAR(a, b) CHECK(std::fabs((a) - (b)) < 1e-6)
