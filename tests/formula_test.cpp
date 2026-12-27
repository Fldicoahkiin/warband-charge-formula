#include "formula.h"

#include <cmath>
#include <string>

#include "check.h"

using namespace charge;

namespace {

constexpr std::string_view kInputs[] = {"charge", "speed"};
constexpr std::string_view kOutputs[] = {"keep", "rear"};

double evaluate(const std::string& expression, double charge = 0, double speed = 0) {
    Formula formula;
    FormulaError error;
    Statement statement{"keep", expression, 1};
    if (!formula.compile({&statement, 1}, kInputs, kOutputs, error)) {
        std::printf("  '%s' column %d: %s\n", expression.c_str(), error.column, error.message.c_str());
        return -999;
    }
    double inputs[] = {charge, speed}, outputs[2];
    formula.evaluate(inputs, outputs);
    return outputs[0];
}

FormulaError reject(const std::string& expression) {
    Formula formula;
    FormulaError error;
    Statement statement{"keep", expression, 7};
    CHECK(!formula.compile({&statement, 1}, kInputs, kOutputs, error));
    return error;
}

}  // namespace

TEST(arithmetic_follows_the_usual_precedence) {
    CHECK_NEAR(evaluate("1 + 2 * 3"), 7);
    CHECK_NEAR(evaluate("(1 + 2) * 3"), 9);
    CHECK_NEAR(evaluate("10 - 4 - 3"), 3);
    CHECK_NEAR(evaluate("7 % 4 + 8 / 2 / 2"), 5);
    CHECK_NEAR(evaluate("1.5e2 + .5"), 150.5);
}

TEST(power_binds_tighter_than_minus_and_groups_from_the_right) {
    CHECK_NEAR(evaluate("-2 ^ 2"), -4);
    CHECK_NEAR(evaluate("2 ^ 3 ^ 2"), 512);
    CHECK_NEAR(evaluate("2 ^ -1"), 0.5);
}

TEST(inputs_are_read_by_name) {
    CHECK_NEAR(evaluate("charge * speed", 32, 8.5), 272);
}

TEST(comparisons_give_one_or_zero) {
    CHECK_NEAR(evaluate("(3 > 2) + (3 >= 3) + (2 < 3) + (2 <= 1) + (2 == 2) + (2 != 2)"), 4);
}

TEST(conditional_picks_one_side) {
    CHECK_NEAR(evaluate("charge > 20 ? 0.9 : charge > 10 ? 0.5 : 0.1", 32), 0.9);
    CHECK_NEAR(evaluate("charge > 20 ? 0.9 : charge > 10 ? 0.5 : 0.1", 12), 0.5);
    CHECK_NEAR(evaluate("charge > 20 ? 0.9 : charge > 10 ? 0.5 : 0.1", 8), 0.1);
}

TEST(logic_combines_conditions) {
    CHECK_NEAR(evaluate("charge > 20 and speed > 6", 32, 8), 1);
    CHECK_NEAR(evaluate("charge > 20 and speed > 6", 32, 5), 0);
    CHECK_NEAR(evaluate("charge > 20 or speed > 6", 8, 8), 1);
    CHECK_NEAR(evaluate("not (charge > 20) && !(speed > 6)", 8, 5), 1);
    CHECK_NEAR(evaluate("0 or 0 and 1"), 0);
}

TEST(functions_are_available) {
    CHECK_NEAR(evaluate("clamp(5, 0, 1) + min(2, 3) + max(2, 3)"), 6);
    CHECK_NEAR(evaluate("sqrt(16) + abs(-2) + pow(2, 3)"), 14);
    CHECK_NEAR(evaluate("lerp(10, 20, 0.25)"), 12.5);
    CHECK_NEAR(evaluate("smoothstep(4, 8, 6)"), 0.5);
    CHECK_NEAR(evaluate("smoothstep(4, 8, 9)"), 1);
}

TEST(later_lines_use_earlier_results) {
    Statement statements[] = {{"cost", "500", 1}, {"energy", "charge * speed ^ 2", 2}, {"keep", "sqrt(1 - cost / energy)", 3}};
    Formula formula;
    FormulaError error;
    CHECK(formula.compile(statements, kInputs, kOutputs, error));
    double inputs[] = {32, 10}, outputs[2];
    formula.evaluate(inputs, outputs);
    CHECK_NEAR(outputs[0], std::sqrt(1 - 500.0 / 3200));
}

TEST(outputs_the_formula_leaves_out_are_nan) {
    Statement statement{"rear", "0", 1};
    Formula formula;
    FormulaError error;
    CHECK(formula.compile({&statement, 1}, kInputs, kOutputs, error));
    double inputs[] = {32, 10}, outputs[2];
    formula.evaluate(inputs, outputs);
    CHECK(std::isnan(outputs[0]));
    CHECK_NEAR(outputs[1], 0);
}

TEST(errors_point_at_the_column) {
    FormulaError unknown = reject("0.2 + chrge");
    CHECK(unknown.line == 7);
    CHECK(unknown.column == 7);
    CHECK(unknown.message == "unknown name 'chrge'");
    CHECK(reject("(1 + 2").message == "expected ')' at the end");
    CHECK(reject("1 +").message == "expression ends too early");
    CHECK(reject("1 2").message == "unexpected '2'");
    CHECK(reject("clamp(1, 2)").message == "function 'clamp' takes 3 argument(s), got 2");
    CHECK(reject("sqrt + 1").message == "function 'sqrt' needs '('");
    CHECK(reject("foo(1)").message == "unknown function 'foo'");
    CHECK(reject("1.2.3").message == "bad number '1.2.3'");
    CHECK(reject("speed ＊ 2").message == "unexpected '＊'");
}

TEST(too_deep_expressions_are_rejected) {
    CHECK(reject(std::string(5000, '(') + "1").message == "expression is nested too deeply");
    CHECK(reject(std::string(5000, '-') + "1").message == "expression is nested too deeply");
}

TEST(names_cannot_be_reused) {
    Statement statements[] = {{"charge", "1", 4}, {"keep", "charge", 5}};
    Formula formula;
    FormulaError error;
    CHECK(!formula.compile(statements, kInputs, kOutputs, error));
    CHECK(error.line == 4);
    CHECK(error.message == "'charge' is already defined");
}

TEST(a_formula_must_set_an_output) {
    Statement statement{"other", "1", 3};
    Formula formula;
    FormulaError error;
    CHECK(!formula.compile({&statement, 1}, kInputs, kOutputs, error));
    CHECK(error.message == "no line sets 'keep'");
}
