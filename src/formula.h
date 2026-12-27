// 公式：把一组「名字 = 表达式」编译成后缀指令，每次撞击求值一次。不依赖 Windows 和游戏。
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace charge {

// 公式里能用的函数。加函数只需在 formula.cpp 的 kFunctions 里加一行。
struct Function {
    std::string_view name;
    int arity;
    double (*call)(const double* args);
};
std::span<const Function> functions();

struct Statement {
    std::string name;
    std::string expression;
    int line;  // 在配置文件里的行号，报错用
};

struct FormulaError {
    int line = 0;
    int column = 0;  // 表达式内的列，从 1 开始
    std::string message;
};

class Formula {
public:
    // inputs 是输入变量名，求值时按同样的顺序给值。语句按先后执行，后面的能用前面的结果。
    // 名字在 outputs 里的语句是输出，至少要有一条。失败时返回 false，原有内容不变。
    bool compile(std::span<const Statement> statements, std::span<const std::string_view> inputs, std::span<const std::string_view> outputs, FormulaError& error);

    // 按 compile 时的顺序写出各个输出，公式没有给出的写 NaN。不分配内存，不抛异常。
    void evaluate(std::span<const double> inputs, std::span<double> outputs) const;

private:
    friend class Parser;
    enum class Op : std::uint8_t {
        number, load, store, negate, logical_not, add, subtract, multiply, divide, modulo, power,
        less, less_equal, greater, greater_equal, equal, not_equal, call, jump, jump_if_false, to_bool,
    };
    struct Instruction {
        Op op;
        std::uint16_t index = 0;
        double value = 0;
    };
    static constexpr std::size_t kMaxSlots = 64;  // 输入加中间变量
    static constexpr std::size_t kMaxStack = 64;

    std::vector<Instruction> code_;
    std::size_t input_count_ = 0;
    std::vector<int> outputs_;  // 每个输出所在的位置，-1 为公式没有给出
};

}  // namespace charge
