#include <ioj/levels/logic_payload_store.h>

#include <ioj/require.h>

#include <cassert>
#include <cstdint>
#include <utility>

namespace ioj::levels {
namespace {
template <typename Ref, typename Payload, typename Kind>
auto append(std::vector<Payload>& rows, Payload&& value, Kind kind) -> Ref {
    auto const index{rows.size()};
    require(index <= Ref::index_layout.value_mask,
            "Level logic payload index exceeds its packed field");

    Ref const ref{static_cast<std::uint32_t>(index), kind};
    rows.push_back(std::move(value));
    return ref;
}
}

auto LogicPayloadStore::add(AllExpr value) -> ExpressionRef {
    return append<ExpressionRef>(all, std::move(value), AllExpr::type());
}
auto LogicPayloadStore::add(AnyExpr value) -> ExpressionRef {
    return append<ExpressionRef>(any, std::move(value), AnyExpr::type());
}
auto LogicPayloadStore::add(NotExpr value) -> ExpressionRef {
    return append<ExpressionRef>(negations, std::move(value), NotExpr::type());
}
auto LogicPayloadStore::add(XorExpr value) -> ExpressionRef {
    return append<ExpressionRef>(exclusive_or, std::move(value), XorExpr::type());
}
auto LogicPayloadStore::add(EntityDestroyedExpr value) -> ExpressionRef {
    return append<ExpressionRef>(destroyed, std::move(value), EntityDestroyedExpr::type());
}
auto LogicPayloadStore::add(EntityReachedPositionExpr value) -> ExpressionRef {
    return append<ExpressionRef>(
        reached_position, std::move(value), EntityReachedPositionExpr::type());
}
auto LogicPayloadStore::add(TimerElapsedExpr value) -> ExpressionRef {
    return append<ExpressionRef>(elapsed, std::move(value), TimerElapsedExpr::type());
}
auto LogicPayloadStore::add(LatchedTrueExpr value) -> ExpressionRef {
    return append<ExpressionRef>(latched_true, std::move(value), LatchedTrueExpr::type());
}
auto LogicPayloadStore::add(LatchedFalseExpr value) -> ExpressionRef {
    return append<ExpressionRef>(latched_false, std::move(value), LatchedFalseExpr::type());
}
auto LogicPayloadStore::add(EntityKillsReachedExpr value) -> ExpressionRef {
    return append<ExpressionRef>(kills_reached, std::move(value), EntityKillsReachedExpr::type());
}
auto LogicPayloadStore::add(WinEffect value) -> EffectRef {
    return append<EffectRef>(wins, std::move(value), EffectKind::Win);
}
auto LogicPayloadStore::add(ChangePointsEffect value) -> EffectRef {
    return append<EffectRef>(points_changes, std::move(value), EffectKind::ChangePoints);
}
auto LogicPayloadStore::add(StopEffect) -> EffectRef {
    return EffectRef{0, EffectKind::Stop};
}
auto LogicPayloadStore::add(SpawnEffect value) -> EffectRef {
    return append<EffectRef>(spawns, std::move(value), EffectKind::Spawn);
}
auto LogicPayloadStore::add(StartTimerEffect value) -> EffectRef {
    return append<EffectRef>(timer_starts, std::move(value), EffectKind::StartTimer);
}

auto LogicPayloadStore::contains(ExpressionRef ref) const -> bool {
    switch (ref.kind()) {
        case ExprKind::All:
            return ref.index() < all.size();
        case ExprKind::Any:
            return ref.index() < any.size();
        case ExprKind::Not:
            return ref.index() < negations.size();
        case ExprKind::Xor:
            return ref.index() < exclusive_or.size();
        case ExprKind::EntityDestroyed:
            return ref.index() < destroyed.size();
        case ExprKind::EntityReachedPosition:
            return ref.index() < reached_position.size();
        case ExprKind::TimerElapsed:
            return ref.index() < elapsed.size();
        case ExprKind::LatchedTrue:
            return ref.index() < latched_true.size();
        case ExprKind::LatchedFalse:
            return ref.index() < latched_false.size();
        case ExprKind::EntityKillsReached:
            return ref.index() < kills_reached.size();
    }
    return false;
}
auto LogicPayloadStore::contains(EffectRef ref) const -> bool {
    switch (ref.kind()) {
        case EffectKind::Win:
            return ref.index() < wins.size();
        case EffectKind::ChangePoints:
            return ref.index() < points_changes.size();
        case EffectKind::Stop:
            return ref.index() == 0;
        case EffectKind::Spawn:
            return ref.index() < spawns.size();
        case EffectKind::StartTimer:
            return ref.index() < timer_starts.size();
    }
    return false;
}
auto LogicPayloadStore::latch_index(ExpressionRef ref) const -> LatchIndex {
    assert(ref.kind() == ExprKind::LatchedTrue || ref.kind() == ExprKind::LatchedFalse);
    return ref.kind() == ExprKind::LatchedTrue ? latched_true[ref.index()].latch
                                               : latched_false[ref.index()].latch;
}
auto LogicPayloadStore::children(ExpressionRef ref) const -> std::span<ExprIndex const> {
    switch (ref.kind()) {
        case ExprKind::All:
            return all[ref.index()].children;
        case ExprKind::Any:
            return any[ref.index()].children;
        case ExprKind::Not:
            return negations[ref.index()].children;
        case ExprKind::Xor:
            return exclusive_or[ref.index()].children;
        default:
            return {};
    }
}
}
