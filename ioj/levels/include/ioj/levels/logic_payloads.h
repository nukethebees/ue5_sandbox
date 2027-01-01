#pragma once

#include "ioj/constrained_numbers.h"
#include "ioj/constrained_vectors.h"
#include "ioj/kill_count.h"
#include "ioj/levels/identifiers.h"
#include "ioj/levels/logic_indices.h"
#include "ioj/levels/team.h"
#include "ioj/points.h"
#include "ioj/s7/record_schema.h"
#include <ioj/expr_kind.h>
#include <ioj/virtual_array.h>

#include <array>
#include <string_view>
namespace ioj::levels {
struct EntityDestroyedExpr {
    bool operator==(EntityDestroyedExpr const&) const = default;
    ioj::levels::EntityId entity{};
    static constexpr ExprKind type() { return ExprKind::EntityDestroyed; }
};
struct EntityReachedPositionExpr {
    bool operator==(EntityReachedPositionExpr const&) const = default;
    ioj::levels::EntityId entity{};
    ioj::FiniteVector<float, 3> position{};
    ioj::NonNegativeFinite<double> radius{};
    static constexpr ExprKind type() { return ExprKind::EntityReachedPosition; }
};
struct EntityKillsReachedExpr {
    bool operator==(EntityKillsReachedExpr const&) const = default;
    VirtualArray<EntityId> entities{};
    ioj::KillCount kills{};
    static constexpr ExprKind type() { return ExprKind::EntityKillsReached; }
};
struct TimerElapsedExpr {
    bool operator==(TimerElapsedExpr const&) const = default;
    ioj::levels::TimerIndex timer{};
    static constexpr ExprKind type() { return ExprKind::TimerElapsed; }
};
struct LatchedTrueExpr {
    bool operator==(LatchedTrueExpr const&) const = default;
    ioj::levels::LatchIndex latch{};
    static constexpr ExprKind type() { return ExprKind::LatchedTrue; }
};
struct LatchedFalseExpr {
    bool operator==(LatchedFalseExpr const&) const = default;
    ioj::levels::LatchIndex latch{};
    static constexpr ExprKind type() { return ExprKind::LatchedFalse; }
};
struct ChangePointsEffect {
    bool operator==(ChangePointsEffect const&) const = default;
    Team team{};
    PointsChange delta{};
};
struct WinEffect {
    bool operator==(WinEffect const&) const = default;
    Team team{};
};
struct StopEffect {
    bool operator==(StopEffect const&) const = default;
};
struct SpawnEffect {
    bool operator==(SpawnEffect const&) const = default;
    SpawnGroupIndex group{};
};
struct StartTimerEffect {
    bool operator==(StartTimerEffect const&) const = default;
    TimerIndex timer{};
    ioj::NonNegativeFinite<double> seconds{};
};
} // namespace ioj::levels
namespace ioj::s7 {
template <>
struct RecordSchema<levels::EntityDestroyedExpr> {
    static constexpr std::string_view tag{"entity-destroyed"};
    static constexpr std::array<std::string_view, 1> field_names{"entity"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::EntityReachedPositionExpr> {
    static constexpr std::string_view tag{"entity-reached-position"};
    static constexpr std::array<std::string_view, 3> field_names{"entity", "position", "radius"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::EntityKillsReachedExpr> {
    static constexpr std::string_view tag{"entity-kills-reached"};
    static constexpr std::array<std::string_view, 2> field_names{"entities", "kills"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::TimerElapsedExpr> {
    static constexpr std::string_view tag{"timer-elapsed"};
    static constexpr std::array<std::string_view, 1> field_names{"timer"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::LatchedTrueExpr> {
    static constexpr std::string_view tag{"latched-true"};
    static constexpr std::array<std::string_view, 1> field_names{"latch"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::LatchedFalseExpr> {
    static constexpr std::string_view tag{"latched-false"};
    static constexpr std::array<std::string_view, 1> field_names{"latch"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::ChangePointsEffect> {
    static constexpr std::string_view tag{"change-points"};
    static constexpr std::array<std::string_view, 2> field_names{"team", "delta"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::WinEffect> {
    static constexpr std::string_view tag{"win"};
    static constexpr std::array<std::string_view, 1> field_names{"team"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::StopEffect> {
    static constexpr std::string_view tag{"stop"};
    static constexpr std::array<std::string_view, 0> field_names{};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::SpawnEffect> {
    static constexpr std::string_view tag{"spawn"};
    static constexpr std::array<std::string_view, 1> field_names{"group"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
namespace ioj::s7 {
template <>
struct RecordSchema<levels::StartTimerEffect> {
    static constexpr std::string_view tag{"start-timer"};
    static constexpr std::array<std::string_view, 2> field_names{"timer", "seconds"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
