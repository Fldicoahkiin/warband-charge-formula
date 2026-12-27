#include "config.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#include "check.h"

using namespace charge;

namespace {

Hit hit(int charge, float speed, int riding = 0, float vanilla = 0.5f) {
    Hit h;
    h.charge = charge;
    h.riding = riding;
    h.has_rider = true;
    h.horse_velocity[1] = speed;
    h.vanilla = vanilla;
    return h;
}

std::string shipped() {
    std::ifstream file(CONFIG_FILE, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

Config shipped(const std::string& use) {
    std::string text = shipped(), error;
    text.replace(text.find("use = vanilla"), 13, "use = " + use);
    Config config;
    if (!parse_config(text, config, error)) std::printf("  %s\n", error.c_str());
    CHECK(config.use == use);
    return config;
}

std::string error_of(const std::string& text) {
    Config config;
    std::string error;
    CHECK(!parse_config(text, config, error));
    return error;
}

}  // namespace

TEST(shipped_vanilla_formula_equals_the_engine) {
    Config config = shipped("vanilla");
    float worst = 0;
    for (int charge = 0; charge <= 120; ++charge) {
        for (int riding = 0; riding <= 15; ++riding) {
            float engine = std::clamp(float(charge) * 0.014f + 0.25f + float(riding) * 0.014f, 0.0f, 0.7f);
            worst = std::max(worst, std::fabs(config.decide(hit(charge, 8, riding, -1)).keep - engine));
        }
    }
    CHECK(worst < 1e-6f);
}

TEST(shipped_energy_formula_rewards_speed_and_charge) {
    Config config = shipped("energy");
    CHECK(config.decide(hit(32, 8)).keep > config.decide(hit(32, 6)).keep);
    CHECK(config.decide(hit(32, 8)).keep > config.decide(hit(12, 8)).keep);
    CHECK(config.decide(hit(8, 4)).keep == 0);
}

TEST(shipped_heavy_cavalry_formula_only_rears_light_horses) {
    Config config = shipped("heavy_cavalry");
    CHECK(!config.decide(hit(32, 5)).rear);
    CHECK(config.decide(hit(12, 5)).rear);
}

TEST(speed_is_relative_to_the_victim) {
    Config config;
    std::string error;
    CHECK(parse_config("[settings]\nuse = a\n[formula a]\nkeep = speed / 100\n", config, error));
    Hit h = hit(10, 8);
    h.victim_velocity[1] = 3;  // 同向逃跑
    CHECK_NEAR(config.decide(h).keep, 0.05f);
    h.victim_velocity[1] = -2;  // 迎面跑来
    CHECK_NEAR(config.decide(h).keep, 0.10f);
}

TEST(keep_stays_between_zero_and_one) {
    Config config;
    std::string error;
    CHECK(parse_config("[settings]\nuse = a\n[formula a]\nkeep = charge - 5\n", config, error));
    CHECK(config.decide(hit(100, 8)).keep == 1);
    CHECK(config.decide(hit(1, 8)).keep == 0);
}

TEST(results_that_are_not_numbers_fall_back_to_the_engine) {
    Config config;
    std::string error;
    CHECK(parse_config("[settings]\nuse = a\n[formula a]\nkeep = sqrt(-charge)\nrear = log(-1)\n", config, error));
    Decision decision = config.decide(hit(10, 8, 0, 0.39f));
    CHECK(decision.keep == 0.39f);
    CHECK(decision.rear);
}

TEST(limits_do_not_hide_a_failed_calculation) {
    for (const char* expression : {"clamp(sqrt(-1), 0, 1)", "min(0.9, sqrt(-1))", "max(sqrt(-1), 0.1)", "smoothstep(0, 1, sqrt(-1))"}) {
        Config config;
        std::string error;
        CHECK(parse_config(std::string("[settings]\nuse = a\n[formula a]\nkeep = ") + expression, config, error));
        CHECK(config.decide(hit(10, 8, 0, 0.39f)).keep == 0.39f);
    }
}

TEST(comments_blank_lines_and_a_bom_are_ignored) {
    Config config;
    std::string error;
    CHECK(parse_config("\xEF\xBB\xBF; note\r\n[settings]\r\nuse = a # why\r\nlog_hits = 1\r\n\r\n[formula a]\r\nkeep = 1 ; all\r\n", config, error));
    CHECK(config.use == "a");
    CHECK(config.log_hits);
}

TEST(config_errors_name_the_line_and_column) {
    CHECK(error_of("[settings]\nuse = a\n[formula a]\nkeep = 0.2 + chrge\n") == "line 4, column 14: unknown name 'chrge' (formula 'a')");
    CHECK(error_of("[settings]\nuse = b\n[formula a]\nkeep = 1\n") == "line 2: there is no [formula b]");
    CHECK(error_of("[formula a]\nkeep = 1\n") == "[settings] has no 'use = <formula name>'");
    CHECK(error_of("[formula a]\nkeep = 1\n[formula a]\n") == "line 3: formula 'a' is already defined");
    CHECK(error_of("[other]\n") == "line 1: unknown section 'other'");
    CHECK(error_of("[settings]\ncolour = red\n") == "line 2: unknown setting 'colour'");
    CHECK(error_of("keep = 1\n") == "line 1: this line is outside every section");
    CHECK(error_of("[settings]\nuse\n") == "line 2: expected 'name = value'");
    CHECK(error_of("[settings]\nuse = a\n[formula a]\nkeep =\n") == "line 4, column 7: expression ends too early (formula 'a')");
}

TEST(an_empty_expression_is_reported_after_the_equals_sign) {
    CHECK(error_of("[settings]\r\nuse = a\r\n[formula a]\r\nkeep =   ; later\r\n") == "line 4, column 7: expression ends too early (formula 'a')");
}

TEST(formulas_that_are_not_in_use_are_checked_too) {
    CHECK(error_of("[settings]\nuse = a\n[formula a]\nkeep = 1\n[formula b]\nkeep = 1 +\n") == "line 6, column 11: expression ends too early (formula 'b')");
}

TEST(a_broken_file_leaves_the_old_config_in_place) {
    Config config;
    std::string error;
    CHECK(parse_config("[settings]\nuse = a\n[formula a]\nkeep = 0.25\n", config, error));
    CHECK(!parse_config("[settings]\nuse = a\n[formula a]\nkeep = (\n", config, error));
    CHECK(config.decide(hit(10, 8)).keep == 0.25f);
}
