#pragma once

#include "player/application_errors.h"
#include "player/application_work.h"
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace ioj {
struct AvailableLevel {
    levels::LevelDefinition definition;
    std::filesystem::path source_path;
};

struct LaunchRequest {
    AvailableLevel level;
    levels::LaunchOptions options;
    bool direct{};
};

struct ApplicationQueue {
    void push(LoopControl kind) {
        assert(kind == LoopControl::ReturnToMainMenu || kind == LoopControl::Quit ||
               kind == LoopControl::Ready || kind == LoopControl::Completed);
        order.emplace_back(0, kind);
    }

    void launch(LaunchRequest request) {
        auto const index{launches.size()};
        assert(index <= ApplicationWork::index_layout.value_mask);
        launches.push_back(std::move(request));
        order.emplace_back(static_cast<std::uint32_t>(index), LoopControl::Launch);
    }

    void recover_to_main_menu(ErrorHandle error) {
        auto const index{std::to_underlying(error)};
        assert(index <= ApplicationWork::index_layout.value_mask);
        order.emplace_back(static_cast<std::uint32_t>(index), LoopControl::RecoverToMainMenu);
    }

    void clear() {
        order.clear();
        launches.clear();
    }

    std::vector<ApplicationWork> order;
    std::vector<LaunchRequest> launches;
};
}
