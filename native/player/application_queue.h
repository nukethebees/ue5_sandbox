#pragma once

#include "player/application_work.h"
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/require.h>
#include <ioj/sim/levels/level_result.h>

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
struct AvailableLevel {
    levels::LevelDefinition definition;
    std::string source_path;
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
    explicit ApplicationQueue(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : order{&memory}
        , launches{&memory}
        , level_results_{&memory} {}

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
        level_results_.push_back(result);
        order.push_back(ApplicationWork::make_completed());
    }

    auto has_level_result() const -> bool { return !level_results_.empty(); }
    auto take_level_result() -> sim::LevelResult {
        assert(has_level_result());
        auto const result{level_results_.back()};
        level_results_.clear();
        return result;
    }
    auto take_pending_level_result() -> std::optional<sim::LevelResult> {
        if (!has_level_result()) {
            return {};
        }
        return take_level_result();
    }

    void finish_batch() {
        order.clear();
        launches.clear();
        if (has_level_result()) {
            // The active level can end before Unreal has received its final frame.
            order.push_back(ApplicationWork::make_completed());
        }
    }

    std::pmr::vector<ApplicationWork> order;
    std::pmr::vector<LaunchRequest> launches;
  private:
    std::pmr::vector<sim::LevelResult> level_results_;
};
}
