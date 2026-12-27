// 配置文件：解析、选出正在使用的公式并编译。不依赖 Windows。
#pragma once
#include <string>
#include <string_view>

#include "formula.h"
#include "inputs.h"

namespace charge {

struct Decision {
    float keep = 0;    // 撞完保留的速度比例，0～1
    bool rear = true;  // 是否保留引擎「掉速太多就人立停下」的规则
};

struct Config {
    std::string use;        // 正在使用的公式名
    bool log_hits = false;  // 每次撞击在日志里写一行
    Formula formula;

    // 公式没给出或算不出有限的数时，用引擎自己的值。
    Decision decide(const Hit& hit) const;
};

// 成功时返回 true。失败时 config 不变，error 形如「line 12, column 8: ...」。
bool parse_config(std::string_view text, Config& config, std::string& error);

}  // namespace charge
