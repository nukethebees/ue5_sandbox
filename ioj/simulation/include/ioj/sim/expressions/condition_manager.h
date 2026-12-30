#pragma once
#include <ioj/sim/expressions/expr_leaves.h>
#include <ioj/sim/expressions/expr_operators.h>
#include <ioj/sim/expressions/latch_memory.h>

#include <cstddef>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::levels {
struct ExpressionRef;
struct LogicPayloadStore;
}

namespace ioj::sim {
struct ExprCompilationContext;
struct ExprEvaluationContext;

struct LatchInput {
    ExprHandle when;
    ExprHandle value;
};

// Own Boolean expressions and persistent latch state.
class ConditionManager {
  public:
    explicit ConditionManager(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource()) noexcept
        : composites_{memory}
        , leaves_{memory}
        , latch_inputs_{&memory}
        , latch_states_{&memory}
        , active_latches_{&memory} {}

    /* **************************************** */
    // Compilation
    /* **************************************** */
    // Require one output handle per input expression, in input order.
    void append(levels::LogicPayloadStore const& payloads,
                std::span<levels::ExpressionRef const> expressions,
                ExprCompilationContext const& ctx,
                std::span<ExprHandle> references);
    auto add_timer_elapsed(TimerHandle timer) -> ExprHandle;
    auto add_latch(LatchInput input) -> LatchHandle;

    /* **************************************** */
    // Evaluation
    /* **************************************** */
    void commit_latches() noexcept;
    // Evaluate with committed latch values, then capture next-tick latch inputs.
    void evaluate(ExprEvaluationContext const& inputs);

    /* **************************************** */
    // Inspection
    /* **************************************** */
    auto num_expressions() const noexcept -> std::size_t {
        return composites_.results.size() + leaves_.num_leaves();
    }
    auto result(ExprHandle expression) const noexcept -> bool;
    auto children(ExprHandle expression) const noexcept -> std::span<ExprHandle const>;
    auto destroyed_entity(ExprHandle expression) const noexcept -> LevelEntityRef;
    auto latched_true_value(ExprHandle expression) const noexcept -> ExprHandle;
    // Return the committed state, excluding pending captures.
    auto latch_state(LatchHandle handle) const noexcept -> LatchState;

  private:
    void evaluate_latches() noexcept;
    auto is_valid(LatchHandle handle) const noexcept -> bool;
    void evaluate_composites() noexcept;
    void evaluate_leaves(ExprEvaluationContext const& inputs);
    void evaluate_destroyed(std::span<LeafIndex const> run, ExprEvaluationContext const& inputs);
    void evaluate_elapsed(std::span<LeafIndex const> run,
                          ExprEvaluationContext const& inputs) noexcept;
    void evaluate_kills(std::span<LeafIndex const> run, ExprEvaluationContext const& inputs);
    void evaluate_reached_position(std::span<LeafIndex const> run,
                                   ExprEvaluationContext const& inputs);

    ExprOperators composites_;
    ExprLeaves leaves_;

    std::pmr::vector<LatchInput> latch_inputs_;
    std::pmr::vector<LatchMemory> latch_states_;
    std::pmr::vector<LatchHandle> active_latches_;
};
}
