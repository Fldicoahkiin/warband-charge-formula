#include "config.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace charge {
namespace {

std::string_view trim(std::string_view s) {
    constexpr std::string_view kSpace = " \t\r\n\v\f";
    std::size_t begin = s.find_first_not_of(kSpace);
    if (begin == std::string_view::npos) return {};
    return s.substr(begin, s.find_last_not_of(kSpace) - begin + 1);
}

std::string at(int line, int column, std::string_view message) {
    std::string text;
    if (line > 0) text += "line " + std::to_string(line);
    if (column > 0) text += ", column " + std::to_string(column);
    if (!text.empty()) text += ": ";
    return text += message;
}

struct Source {
    int line = 0;
    std::vector<Statement> statements;
    std::vector<int> columns;  // 各条表达式在原行里的起始列
};

}  // namespace

bool parse_config(std::string_view text, Config& config, std::string& error) {
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
    Config next;
    std::map<std::string, Source, std::less<>> formulas;
    Source* formula = nullptr;
    enum { none, settings, in_formula } section = none;
    int use_line = 0;

    int line = 0;
    while (!text.empty()) {
        std::size_t end = std::min(text.find('\n'), text.size());
        std::string_view raw = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        ++line;
        std::string_view content = trim(raw.substr(0, raw.find_first_of(";#")));
        if (content.empty()) continue;

        if (content.front() == '[') {
            if (content.back() != ']') return error = at(line, 0, "expected ']' at the end"), false;
            std::string_view title = trim(content.substr(1, content.size() - 2));
            if (title == "settings") {
                section = settings;
            } else if (title.substr(0, 8) == "formula " && !trim(title.substr(8)).empty()) {
                std::string name(trim(title.substr(8)));
                auto [found, added] = formulas.try_emplace(name);
                if (!added) return error = at(line, 0, "formula '" + name + "' is already defined"), false;
                formula = &found->second;
                formula->line = line;
                section = in_formula;
            } else {
                return error = at(line, 0, "unknown section '" + std::string(title) + "'"), false;
            }
            continue;
        }

        std::size_t equals = content.find('=');
        if (equals == std::string_view::npos) return error = at(line, 0, "expected 'name = value'"), false;
        std::string_view key = trim(content.substr(0, equals)), value = trim(content.substr(equals + 1));
        if (section == in_formula) {
            formula->statements.push_back({std::string(key), std::string(value), line});
            // 表达式为空时指向这一行内容的末尾
            formula->columns.push_back(int((value.empty() ? content.data() + content.size() : value.data()) - raw.data()));
        } else if (section == settings) {
            if (key == "use") {
                next.use = value;
                use_line = line;
            } else if (key == "log_hits") {
                if (value != "0" && value != "1") return error = at(line, 0, "log_hits must be 0 or 1"), false;
                next.log_hits = value == "1";
            } else {
                return error = at(line, 0, "unknown setting '" + std::string(key) + "'"), false;
            }
        } else {
            return error = at(line, 0, "this line is outside every section"), false;
        }
    }

    if (next.use.empty()) return error = "[settings] has no 'use = <formula name>'", false;
    if (!formulas.contains(next.use)) return error = at(use_line, 0, "there is no [formula " + next.use + "]"), false;

    std::vector<std::string_view> names;
    for (const Input& input : inputs()) names.push_back(input.name);
    // 没在用的公式也编译一遍，写错了当场就能看到
    for (const auto& [name, source] : formulas) {
        Formula compiled;
        FormulaError problem;
        if (!compiled.compile(source.statements, names, kOutputNames, problem)) {
            int column = problem.column;
            for (std::size_t i = 0; i < source.statements.size(); ++i) {
                if (column > 0 && source.statements[i].line == problem.line) column += source.columns[i];
            }
            return error = at(problem.line ? problem.line : source.line, column, problem.message + " (formula '" + name + "')"), false;
        }
        if (name == next.use) next.formula = std::move(compiled);
    }
    config = std::move(next);
    return true;
}

Decision Config::decide(const Hit& hit) const {
    std::span<const Input> table = inputs();
    double values[kMaxInputs], results[kOutputCount];
    for (std::size_t i = 0; i < table.size(); ++i) values[i] = table[i].value(hit);
    formula.evaluate({values, table.size()}, results);
    Decision decision{hit.vanilla, true};
    if (std::isfinite(results[kKeep])) decision.keep = float(std::clamp(results[kKeep], 0.0, 1.0));
    if (std::isfinite(results[kRear])) decision.rear = results[kRear] != 0;
    return decision;
}

}  // namespace charge
