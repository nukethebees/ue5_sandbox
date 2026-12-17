#include "app/active_level.h"
#include "app/application.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/host/messages.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>

namespace ioj {
namespace {
using simulation_benchmark::FramePresenter;

template <class Callback>
auto frame_presenter(Callback& callback) -> FramePresenter {
    return {&callback,
            [](void* context,
               double seconds,
               FramePresenter::Completion const& completion) -> FramePresenter::Result {
                return (*static_cast<Callback*>(context))(seconds, completion);
            }};
}
}

auto Application::run_rendered_benchmark(ActiveLevel& level,
                                         levels::LevelDefinition const& definition,
                                         simulation_benchmark::BenchmarkOptions const& benchmark,
                                         host::UnrealMessages& incoming,
                                         std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    auto present =
        [&](double seconds,
            std::optional<sim::LevelResult> const& completion) -> std::expected<void, std::string> {
        if (completion) {
            work_.complete_level(*completion);
        }
        for (;;) {
            auto frame{bridge::level_frame(level.simulation, level.frame_storage)};
            level.presentation.update(level.simulation.clock(), seconds, frame);
            endpoint_.present_frame({seconds, frame});
            if (auto result{tick_presentation(incoming)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{consume_level_replies(incoming, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            if (auto result{process_input(previous_input, level)}; !result) {
                return std::unexpected{errors_.message(result.error())};
            }
            for (std::size_t index{}; index < work_.order.size(); ++index) {
                auto const item{work_.order[index]};
                if (auto status{check_probe_transition(item)}; !status) {
                    return std::unexpected{errors_.message(status.error())};
                }
                if (item.kind() == LoopControl::Navigate ||
                    item.kind() == LoopControl::CloseSettingsPrompt) {
                    dispatch_level_menu_work(item, level);
                }
            }
            work_.finish_batch();
            if (level.simulation.requested_state() != sim::LevelState::Paused) {
                return {};
            }
            level.simulation.advance(0.0);
            seconds = 0.0;
        }
    };
    auto result{simulation_benchmark::measure_workload(
        benchmark, definition, level.simulation, memory_, frame_presenter(present))};
    if (!result) {
        return std::unexpected{
            errors_.add(ApplicationError::TickEngine, std::move(result.error()))};
    }
    if (!simulation_benchmark::write_result(benchmark.output, *result)) {
        return std::unexpected{
            errors_.add(ApplicationError::TickEngine, "Could not write benchmark JSON to stdout")};
    }
    return {};
}
}
