#include "player/active_level.h"
#include "player/application.h"
#include "player/cli_args.h"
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

auto Application::run_benchmark_launch(LaunchRequest request,
                                       CliArgs const& args,
                                       std::size_t& run_index,
                                       memory::BumpResource& arena,
                                       host::UnrealMessages& incoming,
                                       std::size_t& next_work,
                                       std::chrono::steady_clock::time_point& previous_input)
    -> std::expected<bool, ErrorHandle> {
    auto const options{simulation_benchmark::options_for_run(args.benchmark, run_index++)};
    if (auto result{run_level_session(
            std::move(request), &options, arena, incoming, next_work, previous_input)};
        !result) {
        return std::unexpected{result.error()};
    }
    if (run_index == simulation_benchmark::run_count(args.benchmark)) {
        return true;
    }
    if (auto next{queue_direct_launch(args)}; !next) {
        return std::unexpected{next.error()};
    }
    return false;
}
auto Application::run_rendered_benchmark(ActiveLevel& level,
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
            auto frame{bridge::level_frame(level.simulation)};
            level.presentation.update(
                level.simulation.clock().get_completed_ticks(), seconds, frame);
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
        benchmark, level.source.definition, level.simulation, memory_, frame_presenter(present))};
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
