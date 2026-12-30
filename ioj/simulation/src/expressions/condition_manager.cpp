#include <ioj/sim/expressions/condition_manager.h>

#include <ioj/frame_array.h>
#include <ioj/kill_count.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/profiling/scope.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/entity_query_scratch.h>
#include <ioj/sim/expressions/expr_compilation_context.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/expressions/expr_result.h>
#include <ioj/sim/expressions/leaf_data_handle.h>
#include <ioj/sim/expressions/timers.h>
#include <ioj/vector_value_math.h>
#include <ioj/vector_views.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <utility>

namespace ioj::sim {
namespace expr_compilation_detail {
auto append_reached_position(ReachedPositionConditions& rows,
                             LevelEntityRef entity,
                             levels::EntityReachedPositionExpr const& condition) noexcept
    -> LeafDataIndex {
    rows.reserve(rows.size() + 1);
    auto const row{rows.unchecked_add_uninitialised(1)};
    Vec3fView<false> const positions{
        rows.size(), rows.positions_xs(), rows.positions_ys(), rows.positions_zs()};
    rows.reached_entities()[row] = entity;
    positions.set(row, condition.position.get());
    rows.radius_squared()[row] = condition.radius.get() * condition.radius.get();
    return row;
}

struct ExpressionVisit {
    levels::ExprIndex node;
    std::size_t next_child{};
};

void build_expression_order(levels::LogicPayloadStore const& payloads,
                            std::span<levels::ExpressionRef const> const expressions,
                            memory::MemoryResource& scratch,
                            FrameArray<levels::ExprIndex>& order) noexcept {
    assert(std::in_range<levels::ExprIndex>(expressions.size()));
    auto const count{static_cast<levels::ExprIndex>(expressions.size())};
    order.reserve(count);
    FrameArray<bool> visited{&scratch};
    visited.set_num(count);
    FrameArray<ExpressionVisit> stack{&scratch};

    for (levels::ExprIndex index{}; index < count; ++index) {
        if (visited[index]) {
            continue;
        }

        visited[index] = true;
        stack.add({index});

        while (!stack.is_empty()) {
            auto const last{stack.num() - 1};
            auto& [node, next_child]{stack[last]};
            // select the current traversal node.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
            auto const children{payloads.children(expressions[node])};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            if (next_child == children.size()) {
                order.add(node);
                stack.remove_at_swap(last);
            } else {
                auto const child{children[next_child++]};
                if (!visited[child]) {
                    visited[child] = true;
                    stack.add({child});
                }
            }
        }
    }
}
}

/* **************************************** */
// Compilation
/* **************************************** */
void ConditionManager::append(levels::LogicPayloadStore const& payloads,
                              std::span<levels::ExpressionRef const> const expressions,
                              ExprCompilationContext const& ctx,
                              std::span<ExprHandle> const references) {
    assert(references.size() == expressions.size());

    auto& leaves{leaves_};
    auto& composites{composites_};
    auto size = [](auto const& values) noexcept {
        return static_cast<std::uint32_t>(values.size());
    };
    FrameArray<levels::ExprIndex> order{&ctx.scratch};
    expr_compilation_detail::build_expression_order(payloads, expressions, ctx.scratch, order);

    for (auto const index : order) {
        auto const expression{expressions[index]};
        auto const kind{expression.kind()};
        if (is_composite(kind)) {
            auto& rows{composites.rows};
            rows.reserve(rows.size() + 1);
            auto const composite{rows.unchecked_add_uninitialised(1)};
            references[index] = ExprHandle{composite, kind};
            rows.results()[composite] = 0;
            rows.kinds()[composite] = kind;

            // select this expression's children.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
            auto const children{payloads.children(expression)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
            rows.child_ranges()[composite] = {composites.children.size(), size(children)};
            for (auto const child : children) {
                composites.children.push_back(references[child]);
            }

            continue;
        }

        leaves.rows.reserve(leaves.num_leaves() + 1);
        auto const leaf{leaves.rows.unchecked_add_uninitialised(1)};
        leaves.rows.results()[leaf] = 0;

        LeafDataIndex data_index{};
        switch (kind) {
            case ExprKind::EntityDestroyed: {
                auto const& condition{payloads.destroyed[expression.index()]};

                data_index = leaves.destroyed_entities.size();
                leaves.destroyed_entities.push_back(ctx.entities.at(condition.entity));
                break;
            }

            case ExprKind::EntityReachedPosition: {
                auto const& condition{payloads.reached_position[expression.index()]};

                data_index = expr_compilation_detail::append_reached_position(
                    leaves.reached, ctx.entities.at(condition.entity), condition);
                break;
            }

            case ExprKind::TimerElapsed: {
                data_index = leaves.timers.size();
                auto const timer_index{payloads.elapsed[expression.index()].timer};
                auto const timer{ctx.timers[timer_index]};
                assert(timer.is_valid());
                leaves.timers.push_back(timer);
                break;
            }

            case ExprKind::LatchedTrue:
                data_index = leaves.true_latches.size();
                leaves.true_latches.emplace_back(payloads.latched_true[expression.index()].latch);
                break;
            case ExprKind::LatchedFalse:
                data_index = leaves.false_latches.size();
                leaves.false_latches.emplace_back(payloads.latched_false[expression.index()].latch);
                break;

            case ExprKind::EntityKillsReached: {
                auto const& condition{payloads.kills_reached[expression.index()]};
                auto& rows{leaves.kills};
                rows.reserve(rows.size() + 1);
                data_index = rows.unchecked_add_uninitialised(1);
                rows.kill_sources()[data_index] = {leaves.kill_entities.size(),
                                                   size(condition.entities)};
                rows.kill_targets()[data_index] = condition.kills;

                for (auto const& entity : condition.entities) {
                    leaves.kill_entities.push_back(ctx.entities.at(entity));
                }

                break;
            }

            default:
                std::unreachable();
        }

        references[index] = ExprHandle{leaf, kind};
        leaves.rows.data_handles()[leaf] = LeafDataHandle{data_index, kind};
        leaves.leaves_by_kind[kind].push_back(leaf);
    }
}
auto ConditionManager::add_timer_elapsed(TimerHandle const timer) noexcept -> ExprHandle {
    assert(timer.is_valid());
    leaves_.rows.reserve(leaves_.num_leaves() + 1);
    auto const leaf{leaves_.rows.unchecked_add_uninitialised(1)};
    auto const data{leaves_.timers.size()};
    leaves_.timers.push_back(timer);
    leaves_.rows.results()[leaf] = 0;
    leaves_.rows.data_handles()[leaf] = LeafDataHandle{data, ExprKind::TimerElapsed};
    leaves_.leaves_by_kind[ExprKind::TimerElapsed].push_back(leaf);
    return ExprHandle{leaf, ExprKind::TimerElapsed};
}

/* **************************************** */
// Lifecycle
/* **************************************** */
void ConditionManager::evaluate(ExprEvaluationContext const& inputs) {
    IOJ_PROFILE_SCOPE("ConditionManager::evaluate");
    std::fill_n(leaves_.rows.results(), leaves_.num_leaves(), ExprResult{});
    evaluate_leaves(inputs);
    evaluate_composites();
    evaluate_latches();
}

/* **************************************** */
// Inspection
/* **************************************** */
auto ConditionManager::result(ExprHandle const expression) const noexcept -> bool {
    auto const results{is_composite(expression.kind()) ? composites_.rows.results()
                                                       : leaves_.rows.results()};
    return results[expression.index()];
}
auto ConditionManager::children(ExprHandle const expression) const noexcept
    -> std::span<ExprHandle const> {
    auto const range{composites_.rows.child_ranges()[expression.index()]};
    return std::span{composites_.children}.subspan(range.offset, range.count);
}
auto ConditionManager::destroyed_entity(ExprHandle const expression) const noexcept
    -> LevelEntityRef {
    auto const data{leaves_.rows.data_handles()[expression.index()]};
    return leaves_.destroyed_entities[data.index()];
}
auto ConditionManager::latched_true_value(ExprHandle const expression) const noexcept
    -> ExprHandle {
    auto const data{leaves_.rows.data_handles()[expression.index()]};
    auto const latch{leaves_.true_latches[data.index()]};
    return latch_inputs_[latch.index()].value;
}

/* **************************************** */
// Composite evaluation
/* **************************************** */
void ConditionManager::evaluate_composites() noexcept {
    auto const count{composites_.rows.size()};
    auto const kinds{composites_.rows.kinds()};
    auto const ranges{composites_.rows.child_ranges()};
    auto const results{composites_.rows.results()};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const kind{kinds[index]};
        auto const range{ranges[index]};
        bool value{kind == ExprKind::All};
        if (kind == ExprKind::Not) {
            value = !result(composites_.children[range.offset]);
        } else {
            auto const end{range.end()};
            for (auto child{range.offset}; child < end; ++child) {
                auto const operand{result(composites_.children[child])};
                switch (kind) {
                    case ExprKind::All:
                        value &= operand;
                        break;
                    case ExprKind::Any:
                        value |= operand;
                        break;
                    case ExprKind::Xor:
                        value ^= operand;
                        break;
                    default:
                        std::unreachable();
                }
            }
        }

        results[index] = value;
    }
}
void ConditionManager::evaluate_leaves(ExprEvaluationContext const& inputs) {
    evaluate_destroyed(leaves_.leaves_by_kind[ExprKind::EntityDestroyed], inputs);
    evaluate_elapsed(leaves_.leaves_by_kind[ExprKind::TimerElapsed], inputs);
    evaluate_kills(leaves_.leaves_by_kind[ExprKind::EntityKillsReached], inputs);

    auto const& positions{leaves_.leaves_by_kind[ExprKind::EntityReachedPosition]};
    if (!positions.empty()) {
        evaluate_reached_position(positions, inputs);
    }

    auto const handles{leaves_.rows.data_handles()};
    auto const results{leaves_.rows.results()};
    for (auto const index : leaves_.leaves_by_kind[ExprKind::LatchedTrue]) {
        results[index] =
            latch_state(leaves_.true_latches[handles[index].index()]) == LatchState::True;
    }

    for (auto const index : leaves_.leaves_by_kind[ExprKind::LatchedFalse]) {
        results[index] =
            latch_state(leaves_.false_latches[handles[index].index()]) == LatchState::False;
    }
}
void ConditionManager::evaluate_destroyed(std::span<LeafIndex const> const run,
                                          ExprEvaluationContext const& inputs) {
    auto const& leaves{leaves_};
    auto const handles{leaves_.rows.data_handles()};
    auto const results{leaves_.rows.results()};

    for (auto const leaf : run) {
        auto const data{handles[leaf].index()};
        auto const id{inputs.entities[leaves.destroyed_entities[data].index()]};

        if (id.is_valid() && inputs.ledger.life_state(id) != LifeState::Alive) {
            results[leaf] = true;
        }
    }
}
void ConditionManager::evaluate_elapsed(std::span<LeafIndex const> const run,
                                        ExprEvaluationContext const& inputs) noexcept {
    auto const& leaves{leaves_};
    auto const handles{leaves_.rows.data_handles()};
    auto const results{leaves_.rows.results()};

    for (auto const leaf : run) {
        auto const data{handles[leaf].index()};

        results[leaf] = inputs.timers.elapsed(leaves.timers[data]);
    }
}
void ConditionManager::evaluate_kills(std::span<LeafIndex const> const run,
                                      ExprEvaluationContext const& inputs) {
    auto const& leaves{leaves_};
    auto const handles{leaves_.rows.data_handles()};
    auto const results{leaves_.rows.results()};

    auto const sources_by_condition{leaves.kills.kill_sources()};
    auto const targets{leaves.kills.kill_targets()};
    for (auto const leaf : run) {
        auto const data{handles[leaf].index()};
        KillCount kills{};
        auto const sources{sources_by_condition[data]};
        auto const sources_end{sources.end()};
        for (auto index{sources.start()}; index < sources_end; ++index) {
            auto const id{inputs.entities[leaves.kill_entities[index].index()]};
            if (id.is_valid()) {
                kills += inputs.ledger.kills(id);
            }
        }

        results[leaf] = kills >= targets[data];
    }
}
void ConditionManager::evaluate_reached_position(std::span<LeafIndex const> const run,
                                                 ExprEvaluationContext const& inputs) {
    auto const& leaves{leaves_};
    auto const handles{leaves_.rows.data_handles()};
    auto const results{leaves_.rows.results()};

    auto const& reached{leaves.reached};
    auto const entities{reached.reached_entities()};
    auto const radius_squared{reached.radius_squared()};
    Vec3fView<true> const positions{
        reached.size(), reached.positions_xs(), reached.positions_ys(), reached.positions_zs()};

    FrameArray<EntityId> ids{&inputs.scratch};
    FrameArray<LeafIndex> live_leaves{&inputs.scratch};
    auto const count{static_cast<std::uint32_t>(run.size())};
    ids.set_num(count);
    live_leaves.set_num(count);
    std::uint32_t live_count{};

    for (auto const leaf : run) {
        auto const data{handles[leaf].index()};
        auto const id{inputs.entities[entities[data].index()]};
        if (!id.is_valid()) {
            continue;
        }

        if (inputs.ledger.life_state(id) == LifeState::Alive) {
            ids[live_count] = id;
            live_leaves[live_count++] = leaf;
        }
    }

    FrameArray<float> xs{&inputs.scratch};
    FrameArray<float> ys{&inputs.scratch};
    FrameArray<float> zs{&inputs.scratch};
    xs.set_num(live_count);
    ys.set_num(live_count);
    zs.set_num(live_count);
    Vec3fView<false> const output{live_count, xs.data(), ys.data(), zs.data()};

    EntityQueryScratch query{&inputs.scratch};
    gather_motion(inputs.tables, query.prepare({ids.data(), live_count}), output);

    for (std::uint32_t row{}; row < live_count; ++row) {
        auto const leaf{live_leaves[row]};
        auto const data{handles[leaf].index()};
        auto const position{output[row]};
        auto const target{positions[data]};

        if (size_squared(position - target) <= radius_squared[data]) {
            results[leaf] = true;
        }
    }
}

/* **************************************** */
// Latches
/* **************************************** */
auto ConditionManager::add_latch(LatchInput const input) noexcept -> LatchHandle {
    assert(input.when.is_valid() && input.value.is_valid());
    assert(latch_states_.size() < LatchHandle::invalid_value);
    LatchHandle const handle{latch_states_.size()};

    latch_inputs_.push_back(input);
    latch_states_.emplace_back();
    active_latches_.push_back(handle);
    return handle;
}
void ConditionManager::evaluate_latches() noexcept {
    for (auto const handle : active_latches_) {
        auto const index{handle.index()};
        auto& state{latch_states_[index]};
        auto const input{latch_inputs_[index]};
        if (state.pending() == LatchState::Unset && result(input.when)) {
            auto const value{result(input.value)};
            state.set_pending(value ? LatchState::True : LatchState::False);
        }
    }
}
void ConditionManager::commit_latches() noexcept {
    for (auto remaining{active_latches_.size()}; remaining > 0; --remaining) {
        auto const index{remaining - 1};
        auto& state{latch_states_[active_latches_[index].index()]};
        auto const pending{state.pending()};
        if (pending != LatchState::Unset) {
            state.set_cached(pending);
            active_latches_[index] = active_latches_[active_latches_.size() - 1];
            active_latches_.remove_suffix(1);
        }
    }
}
auto ConditionManager::latch_state(LatchHandle const handle) const noexcept -> LatchState {
    assert(is_valid(handle));
    return latch_states_[handle.index()].cached();
}
auto ConditionManager::is_valid(LatchHandle const handle) const noexcept -> bool {
    return handle.is_valid() && handle.index() < latch_states_.size();
}

}
