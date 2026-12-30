#pragma once

#include <ioj/levels/all_expr.h>
#include <ioj/levels/any_expr.h>
#include <ioj/levels/logic_handles.h>
#include <ioj/levels/logic_indices.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/levels/not_expr.h>
#include <ioj/levels/xor_expr.h>
#include <ioj/virtual_array.h>

#include <span>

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

    VirtualArray<AllExpr> all;
    VirtualArray<AnyExpr> any;
    VirtualArray<NotExpr> negations;
    VirtualArray<XorExpr> exclusive_or;
    VirtualArray<EntityDestroyedExpr> destroyed;
    VirtualArray<EntityReachedPositionExpr> reached_position;
    VirtualArray<TimerElapsedExpr> elapsed;
    VirtualArray<LatchedTrueExpr> latched_true;
    VirtualArray<LatchedFalseExpr> latched_false;
    VirtualArray<EntityKillsReachedExpr> kills_reached;

    VirtualArray<WinEffect> wins;
    VirtualArray<ChangePointsEffect> points_changes;
    VirtualArray<SpawnEffect> spawns;
    VirtualArray<StartTimerEffect> timer_starts;
};
}
