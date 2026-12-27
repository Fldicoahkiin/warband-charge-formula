#include "formula.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace charge {
namespace {

// 标准库的 fmin 和 fmax 会丢掉 NaN，这里让它传下去，算错的公式才会退回原版
double least(double a, double b) { return std::isnan(a) || std::isnan(b) ? a + b : std::fmin(a, b); }
double most(double a, double b) { return std::isnan(a) || std::isnan(b) ? a + b : std::fmax(a, b); }

constexpr Function kFunctions[] = {
    {"abs", 1, [](const double* a) { return std::fabs(a[0]); }},
    {"sign", 1, [](const double* a) { return double((a[0] > 0) - (a[0] < 0)); }},
    {"sqrt", 1, [](const double* a) { return std::sqrt(a[0]); }},
    {"exp", 1, [](const double* a) { return std::exp(a[0]); }},
    {"log", 1, [](const double* a) { return std::log(a[0]); }},
    {"sin", 1, [](const double* a) { return std::sin(a[0]); }},
    {"cos", 1, [](const double* a) { return std::cos(a[0]); }},
    {"floor", 1, [](const double* a) { return std::floor(a[0]); }},
    {"ceil", 1, [](const double* a) { return std::ceil(a[0]); }},
    {"round", 1, [](const double* a) { return std::round(a[0]); }},
    {"min", 2, [](const double* a) { return least(a[0], a[1]); }},
    {"max", 2, [](const double* a) { return most(a[0], a[1]); }},
    {"pow", 2, [](const double* a) { return std::pow(a[0], a[1]); }},
    // clamp(x, 下限, 上限)
    {"clamp", 3, [](const double* a) { return least(most(a[0], a[1]), a[2]); }},
    // lerp(a, b, t)：t 为 0 得 a，为 1 得 b
    {"lerp", 3, [](const double* a) { return a[0] + (a[1] - a[0]) * a[2]; }},
    // smoothstep(下限, 上限, x)：从 0 平滑过渡到 1
    {"smoothstep", 3, [](const double* a) {
         double t = least(most((a[2] - a[0]) / (a[1] - a[0]), 0.0), 1.0);
         return t * t * (3 - 2 * t);
     }},
};

bool is_name_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool is_name(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

}  // namespace

std::span<const Function> functions() { return kFunctions; }

// 递归下降。优先级从低到高：?:、or、and、比较、加减、乘除、取负与 not、乘方。
class Parser {
public:
    using Op = Formula::Op;

    Parser(std::vector<Formula::Instruction>& code, std::vector<std::string>& names) : code_(code), names_(names) {}

    bool parse(const Statement& statement, FormulaError& error) {
        text_ = statement.expression;
        at_ = 0;
        depth_ = nesting_ = 0;
        error_ = &error;
        error.line = statement.line;
        failed_ = false;
        ternary();
        if (!failed_ && skip() < text_.size()) fail(at_, "unexpected '" + token() + "'");
        return !failed_;
    }

private:
    std::size_t skip() {
        while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_]))) ++at_;
        return at_;
    }

    std::string token() const {
        std::size_t end = at_;
        if (end < text_.size() && is_name(text_[end])) {
            while (end < text_.size() && is_name(text_[end])) ++end;
        } else {
            ++end;
            // 不把一个 UTF-8 字符切开
            while (end < text_.size() && (static_cast<unsigned char>(text_[end]) & 0xC0) == 0x80) ++end;
        }
        return std::string(text_.substr(at_, end - at_));
    }

    void fail(std::size_t at, std::string message) {
        if (failed_) return;
        failed_ = true;
        error_->column = int(at) + 1;
        error_->message = std::move(message);
    }

    bool accept(std::string_view symbol) {
        skip();
        if (text_.substr(at_, symbol.size()) != symbol) return false;
        if (is_name(symbol.back()) && at_ + symbol.size() < text_.size() && is_name(text_[at_ + symbol.size()])) return false;
        at_ += symbol.size();
        return true;
    }

    void expect(std::string_view symbol) {
        if (failed_ || accept(symbol)) return;
        fail(at_, at_ < text_.size() ? "expected '" + std::string(symbol) + "' before '" + token() + "'" : "expected '" + std::string(symbol) + "' at the end");
    }

    // delta 是这条指令执行后栈的高度变化
    std::size_t emit(Op op, int delta, std::uint16_t index = 0, double value = 0) {
        depth_ += delta;
        if (depth_ > int(Formula::kMaxStack)) fail(at_, "expression is too complex");
        code_.push_back({op, index, value});
        return code_.size() - 1;
    }

    void land(std::size_t jump) { code_[jump].index = std::uint16_t(code_.size()); }

    void binary(void (Parser::*operand)(), Op op) {
        (this->*operand)();
        emit(op, -1);
    }

    void ternary() {
        if (++nesting_ > 100) return fail(at_, "expression is nested too deeply");
        either();
        if (!failed_ && accept("?")) {
            std::size_t otherwise = emit(Op::jump_if_false, -1);
            ternary();
            std::size_t end = emit(Op::jump, -1);
            expect(":");
            land(otherwise);
            ternary();
            land(end);
        }
        --nesting_;
    }

    void either() {
        both();
        while (!failed_ && (accept("or") || accept("||"))) {
            std::size_t next = emit(Op::jump_if_false, -1);
            emit(Op::number, 1, 0, 1);
            std::size_t end = emit(Op::jump, -1);
            land(next);
            both();
            emit(Op::to_bool, 0);
            land(end);
        }
    }

    void both() {
        comparison();
        while (!failed_ && (accept("and") || accept("&&"))) {
            std::size_t next = emit(Op::jump_if_false, -1);
            comparison();
            emit(Op::to_bool, 0);
            std::size_t end = emit(Op::jump, -1);
            land(next);
            emit(Op::number, 1, 0, 0);
            land(end);
        }
    }

    void comparison() {
        sum();
        while (!failed_) {
            if (accept("<=")) binary(&Parser::sum, Op::less_equal);
            else if (accept(">=")) binary(&Parser::sum, Op::greater_equal);
            else if (accept("==")) binary(&Parser::sum, Op::equal);
            else if (accept("!=")) binary(&Parser::sum, Op::not_equal);
            else if (accept("<")) binary(&Parser::sum, Op::less);
            else if (accept(">")) binary(&Parser::sum, Op::greater);
            else return;
        }
    }

    void sum() {
        product();
        while (!failed_) {
            if (accept("+")) binary(&Parser::product, Op::add);
            else if (accept("-")) binary(&Parser::product, Op::subtract);
            else return;
        }
    }

    void product() {
        unary();
        while (!failed_) {
            if (accept("*")) binary(&Parser::unary, Op::multiply);
            else if (accept("/")) binary(&Parser::unary, Op::divide);
            else if (accept("%")) binary(&Parser::unary, Op::modulo);
            else return;
        }
    }

    void unary() {
        if (++nesting_ > 100) return fail(at_, "expression is nested too deeply");
        if (accept("-")) {
            unary();
            emit(Op::negate, 0);
        } else if (accept("not") || (skip() < text_.size() && text_[at_] == '!' && text_.substr(at_, 2) != "!=" && accept("!"))) {
            unary();
            emit(Op::logical_not, 0);
        } else {
            accept("+");
            power();
        }
        --nesting_;
    }

    void power() {
        primary();
        if (!failed_ && accept("^")) binary(&Parser::unary, Op::power);  // 右结合，2^-1 可用
    }

    void primary() {
        if (failed_) return;
        std::size_t start = skip();
        if (start >= text_.size()) return fail(start, "expression ends too early");
        char c = text_[start];
        if (accept("(")) {
            ternary();
            return expect(")");
        }
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') return number(start);
        if (is_name_start(c)) return name(start);
        fail(start, "unexpected '" + token() + "'");
    }

    void number(std::size_t start) {
        std::string digits;
        std::size_t end = start;
        while (end < text_.size() && (is_name(text_[end]) || text_[end] == '.' || ((text_[end] == '-' || text_[end] == '+') && (text_[end - 1] == 'e' || text_[end - 1] == 'E')))) digits += text_[end++];
        char* rest = nullptr;
        double value = std::strtod(digits.c_str(), &rest);
        if (rest != digits.c_str() + digits.size() || digits.find_first_of("xXnNpP") != std::string::npos) return fail(start, "bad number '" + digits + "'");
        at_ = end;
        emit(Op::number, 1, 0, value);
    }

    void name(std::size_t start) {
        std::string word = token();
        at_ += word.size();
        if (accept("(")) return call(start, word);
        for (std::size_t i = 0; i < names_.size(); ++i) {
            if (names_[i] != word) continue;
            emit(Op::load, 1, std::uint16_t(i));
            return;
        }
        bool is_function = std::any_of(std::begin(kFunctions), std::end(kFunctions), [&](const Function& f) { return f.name == word; });
        fail(start, is_function ? "function '" + word + "' needs '('" : "unknown name '" + word + "'");
    }

    void call(std::size_t start, const std::string& word) {
        auto function = std::find_if(std::begin(kFunctions), std::end(kFunctions), [&](const Function& f) { return f.name == word; });
        if (function == std::end(kFunctions)) return fail(start, "unknown function '" + word + "'");
        int count = 0;
        if (!accept(")")) {
            do {
                ternary();
                ++count;
            } while (!failed_ && accept(","));
            expect(")");
        }
        if (failed_) return;
        if (count != function->arity) {
            return fail(start, "function '" + word + "' takes " + std::to_string(function->arity) + " argument(s), got " + std::to_string(count));
        }
        emit(Op::call, 1 - count, std::uint16_t(function - std::begin(kFunctions)));
    }

    std::vector<Formula::Instruction>& code_;
    std::vector<std::string>& names_;
    std::string_view text_;
    std::size_t at_ = 0;
    int depth_ = 0;
    int nesting_ = 0;
    bool failed_ = false;
    FormulaError* error_ = nullptr;
};

bool Formula::compile(std::span<const Statement> statements, std::span<const std::string_view> inputs, std::span<const std::string_view> outputs, FormulaError& error) {
    Formula next;
    std::vector<std::string> names(inputs.begin(), inputs.end());
    next.input_count_ = inputs.size();
    next.outputs_.assign(outputs.size(), -1);
    for (const Statement& statement : statements) {
        auto reject = [&](std::string message) {
            error = {statement.line, 0, std::move(message)};
            return false;
        };
        if (statement.name.empty() || !is_name_start(statement.name[0]) || !std::all_of(statement.name.begin(), statement.name.end(), is_name)) {
            return reject("'" + statement.name + "' is not a valid name");
        }
        if (std::find(names.begin(), names.end(), statement.name) != names.end()) return reject("'" + statement.name + "' is already defined");
        if (names.size() >= kMaxSlots) return reject("too many names");
        Parser parser(next.code_, names);
        if (!parser.parse(statement, error)) return false;
        if (next.code_.size() > 4096) return reject("formula is too long");
        next.code_.push_back({Op::store, std::uint16_t(names.size())});
        names.push_back(statement.name);
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            if (statement.name == outputs[i]) next.outputs_[i] = int(names.size()) - 1;
        }
    }
    if (std::all_of(next.outputs_.begin(), next.outputs_.end(), [](int slot) { return slot < 0; })) {
        error = {0, 0, "no line sets '" + std::string(outputs.empty() ? "" : outputs[0]) + "'"};
        return false;
    }
    *this = std::move(next);
    return true;
}

void Formula::evaluate(std::span<const double> inputs, std::span<double> outputs) const {
    std::fill(outputs.begin(), outputs.end(), std::numeric_limits<double>::quiet_NaN());
    if (code_.empty() || inputs.size() != input_count_ || outputs.size() != outputs_.size()) return;
    double slots[kMaxSlots];
    double stack[kMaxStack + 1];
    std::copy(inputs.begin(), inputs.end(), slots);
    double* top = stack;  // 指向下一个空位
    for (std::size_t at = 0; at < code_.size(); ++at) {
        const Instruction& i = code_[at];
        switch (i.op) {
            case Op::number: *top++ = i.value; break;
            case Op::load: *top++ = slots[i.index]; break;
            case Op::store: slots[i.index] = *--top; break;
            case Op::negate: top[-1] = -top[-1]; break;
            case Op::logical_not: top[-1] = top[-1] == 0; break;
            case Op::to_bool: top[-1] = top[-1] != 0; break;
            case Op::add: --top; top[-1] += *top; break;
            case Op::subtract: --top; top[-1] -= *top; break;
            case Op::multiply: --top; top[-1] *= *top; break;
            case Op::divide: --top; top[-1] /= *top; break;
            case Op::modulo: --top; top[-1] = std::fmod(top[-1], *top); break;
            case Op::power: --top; top[-1] = std::pow(top[-1], *top); break;
            case Op::less: --top; top[-1] = top[-1] < *top; break;
            case Op::less_equal: --top; top[-1] = top[-1] <= *top; break;
            case Op::greater: --top; top[-1] = top[-1] > *top; break;
            case Op::greater_equal: --top; top[-1] = top[-1] >= *top; break;
            case Op::equal: --top; top[-1] = top[-1] == *top; break;
            case Op::not_equal: --top; top[-1] = top[-1] != *top; break;
            case Op::call: {
                const Function& f = kFunctions[i.index];
                top -= f.arity;
                *top = f.call(top);
                ++top;
                break;
            }
            case Op::jump: at = i.index - 1u; break;
            case Op::jump_if_false:
                if (*--top == 0) at = i.index - 1u;
                break;
        }
    }
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        if (outputs_[i] >= 0) outputs[i] = slots[outputs_[i]];
    }
}

}  // namespace charge
