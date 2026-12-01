#pragma once

#include "player/application_work.h"
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/require.h>
#include <ioj/sim/levels/level_result.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace ioj {
struct AvailableLevel {
    levels::LevelDefinition definition;
    std::filesystem::path source_path;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LaunchRequest {
    AvailableLevel level;
    levels::LaunchOptions options;
    bool direct{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct ApplicationQueue {
    void close_settings_prompt(PlayerMenu& menu, SettingsPromptResult result) {
        auto const destination{menu.dismiss_settings_prompt()};
        order.push_back(ApplicationWork::make_close_settings_prompt(result));
        if (result != SettingsPromptResult::Stay &&
            destination.kind() != MenuDestinationKind::None) {
            order.push_back(ApplicationWork::make_navigate(destination));
        }
    }

    void launch(LaunchRequest request) {
        auto const index{launches.size()};
        require(index <= LaunchRequestIndex::value_layout.value_mask,
                "Launch request index exceeds its packed field");

        launches.push_back(std::move(request));
        order.push_back(
            ApplicationWork::make_launch(LaunchRequestIndex{static_cast<std::uint32_t>(index)}));
    }

    void recover_to_main_menu(ErrorHandle error) {
        order.push_back(ApplicationWork::make_recover_to_main_menu(error));
    }

    void complete_level(sim::LevelResult result) {
        assert(!has_level_result());
        auto const index{level_results_.size()};
        require(index <= LevelResultIndex::value_layout.value_mask,
                "Level result index exceeds its packed field");
        level_results_.push_back(result);
        order.push_back(
            ApplicationWork::make_completed(LevelResultIndex{static_cast<std::uint32_t>(index)}));
    }

    auto has_level_result() const -> bool { return next_level_result_ < level_results_.size(); }
    auto take_level_result(LevelResultIndex index) -> sim::LevelResult {
        assert(has_level_result());
        assert(index.value() == next_level_result_);
        ++next_level_result_;
        return level_results_[index.value()];
    }
    auto take_pending_level_result() -> std::optional<sim::LevelResult> {
        if (!has_level_result()) {
            return {};
        }
        return take_level_result(LevelResultIndex{static_cast<std::uint32_t>(next_level_result_)});
    }

    void finish_batch() {
        order.clear();
        launches.clear();
        if (has_level_result()) {
            // The active level can end before Unreal has received its final frame.
            level_results_.front() = level_results_.back();
            level_results_.resize(1);
            order.push_back(ApplicationWork::make_completed(LevelResultIndex{0}));
        } else {
            level_results_.clear();
        }
        next_level_result_ = 0;
    }

    std::vector<ApplicationWork> order;
    std::vector<LaunchRequest> launches;
  private:
    std::vector<sim::LevelResult> level_results_;
    std::size_t next_level_result_{};
};
}
