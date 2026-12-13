#pragma once

#include <ioj/levels/all_expr.h>
#include <ioj/levels/any_expr.h>
#include <ioj/levels/logic_handles.h>
#include <ioj/levels/logic_indices.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/levels/not_expr.h>
#include <ioj/levels/xor_expr.h>

#include <span>
#include <vector>

namespace ioj::levels {
struct LogicPayloadStore {
    auto operator==(LogicPayloadStore const&) const -> bool = default;

    auto add(AllExpr value) -> ExpressionRef;
    auto add(AnyExpr value) -> ExpressionRef;
    auto add(NotExpr value) -> ExpressionRef;
    auto add(XorExpr value) -> ExpressionRef;
    auto add(EntityDestroyedExpr value) -> ExpressionRef;
    auto add(EntityReachedPositionExpr value) -> ExpressionRef;
    auto add(TimerElapsedExpr value) -> ExpressionRef;
    auto add(LatchedTrueExpr value) -> ExpressionRef;
    auto add(LatchedFalseExpr value) -> ExpressionRef;
    auto add(EntityKillsReachedExpr value) -> ExpressionRef;

    auto add(WinEffect value) -> EffectRef;
    auto add(ChangePointsEffect value) -> EffectRef;
    auto add(StopEffect) -> EffectRef;
    auto add(SpawnEffect value) -> EffectRef;
    auto add(StartTimerEffect value) -> EffectRef;

    auto contains(ExpressionRef ref) const -> bool;
    auto contains(EffectRef ref) const -> bool;
    auto latch_index(ExpressionRef ref) const -> LatchIndex;
    auto children(ExpressionRef ref) const -> std::span<ExprIndex const>;

    std::vector<AllExpr> all;
    std::vector<AnyExpr> any;
    std::vector<NotExpr> negations;
    std::vector<XorExpr> exclusive_or;
    std::vector<EntityDestroyedExpr> destroyed;
    std::vector<EntityReachedPositionExpr> reached_position;
    std::vector<TimerElapsedExpr> elapsed;
    std::vector<LatchedTrueExpr> latched_true;
    std::vector<LatchedFalseExpr> latched_false;
    std::vector<EntityKillsReachedExpr> kills_reached;

    std::vector<WinEffect> wins;
    std::vector<ChangePointsEffect> points_changes;
    std::vector<SpawnEffect> spawns;
    std::vector<StartTimerEffect> timer_starts;
};
}
