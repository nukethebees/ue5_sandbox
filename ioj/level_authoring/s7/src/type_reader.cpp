#include <ioj/levels/authoring/identifier_reader.h>
#include <ioj/levels/authoring/input_readers.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/require.h>
#include <ioj/s7/record_reader.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <array>
#include <type_traits>
#include <utility>
namespace ioj::s7 {
using namespace levels;

namespace {
template <typename T>
inline constexpr std::type_identity<T> type_c{};

struct PayloadReader {
    template <typename Payload>
    auto operator()(std::type_identity<Payload>) const {
        return store.add(s7::read<Payload>(ast, node, mode));
    }

    LogicPayloadStore& store;
    Ast const& ast;
    NodeIndex node;
    ReadMode mode;
};
}

static auto read_expression(LogicPayloadStore& store,
                            Ast const& ast,
                            NodeIndex node,
                            ReadMode mode,
                            Strings& strings) -> ExpressionRef {
    auto values{tagged_record(ast, node)};

    auto type{try_parse_serialized_expr_kind(ast.text(values.front()))};
    require(type.has_value(), "Unknown expression constructor");
    if (is_composite(*type)) {
        require(values.size() == 2, "Expected an expression with a list of children");
        auto children{s7::read<VirtualArray<ExprIndex>>(ast, values[1], mode)};
        auto const add = [&]<typename T>(std::type_identity<T>) {
            return store.add(T{std::move(children)});
        };
        switch (*type) {
            case ExprKind::All:
                return add(type_c<AllExpr>);
            case ExprKind::Any:
                return add(type_c<AnyExpr>);
            case ExprKind::Not:
                return add(type_c<NotExpr>);
            case ExprKind::Xor:
                return add(type_c<XorExpr>);
            default:
                std::unreachable();
        }
    }
    auto const read = [&]<typename Payload>(std::type_identity<Payload>) {
        return store.add(s7::read<Payload>(ast, node, mode, strings));
    };
    switch (*type) {
        case ExprKind::EntityDestroyed:
            return read(type_c<EntityDestroyedExpr>);
        case ExprKind::EntityReachedPosition:
            return read(type_c<EntityReachedPositionExpr>);
        case ExprKind::EntityKillsReached:
            return read(type_c<EntityKillsReachedExpr>);
        case ExprKind::TimerElapsed:
            return read(type_c<TimerElapsedExpr>);
        case ExprKind::LatchedTrue:
            return read(type_c<LatchedTrueExpr>);
        case ExprKind::LatchedFalse:
            return read(type_c<LatchedFalseExpr>);
        default:
            std::unreachable();
    }
}
static auto read_effect(LogicPayloadStore& store, Ast const& ast, NodeIndex node, ReadMode mode)
    -> EffectRef {
    auto values{tagged_record(ast, node)};

    auto type{try_parse_serialized_effect_kind(ast.text(values.front()))};
    require(type.has_value(), "Unknown effect");
    PayloadReader const read{store, ast, node, mode};
    switch (*type) {
        case EffectKind::Win:
            return read(type_c<WinEffect>);
        case EffectKind::ChangePoints:
            return read(type_c<ChangePointsEffect>);
        case EffectKind::Stop:
            return read(type_c<StopEffect>);
        case EffectKind::Spawn:
            return read(type_c<SpawnEffect>);
        case EffectKind::StartTimer:
            return read(type_c<StartTimerEffect>);
    }
    std::unreachable();
}

template <typename Storage = VirtualArray<EffectRef>>
static auto read_effects(LogicPayloadStore& store, Ast const& ast, NodeIndex node, ReadMode mode)
    -> Storage {
    return s7::read_vector<EffectRef, Storage>(
        ast, node, mode, [&store](Ast const& source, NodeIndex child, ReadMode child_mode) {
            return read_effect(store, source, child, child_mode);
        });
}

template <>
struct TypeReader<SpawnGroupDefinition> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode, Strings& strings)
        -> SpawnGroupDefinition {
        auto fields{s7::read<std::array<RawNode, 2>>(ast, node, mode)};
        auto name{read_lowercase_symbol(ast, fields[0].index)};
        auto entities{s7::read<VirtualArray<EntityId>>(ast, fields[1].index, mode, strings)};
        return SpawnGroupDefinition{std::move(name), std::move(entities)};
    }
};
static auto read_rule(LogicPayloadStore& store, Ast const& ast, NodeIndex node, ReadMode mode)
    -> EventRule {
    auto fields{s7::read<std::array<RawNode, 2>>(ast, node, mode)};
    auto when{s7::read<ExprIndex>(ast, fields[0].index, mode)};
    auto effects{read_effects(store, ast, fields[1].index, mode)};
    return EventRule{when, std::move(effects)};
}

template <>
struct TypeReader<LatchDefinition> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode) -> LatchDefinition {
        auto fields{s7::read<std::array<RawNode, 2>>(ast, node, mode)};
        auto when{s7::read<ExprIndex>(ast, fields[0].index, mode)};
        auto value{s7::read<ExprIndex>(ast, fields[1].index, mode)};
        return LatchDefinition{when, value};
    }
};
auto TypeReader<levels::LogicDefinition>::read(Ast const& ast,
                                               NodeIndex node,
                                               ReadMode mode,
                                               Strings& strings) -> levels::LogicDefinition {
    using namespace levels;
    auto args{record_slots(ast, node, "logic", 6)};
    LogicPayloadStore store;
    auto expressions{s7::read_vector<ExpressionRef, VirtualArray<ExpressionRef>>(
        ast,
        args[0],
        mode,
        [&store, &strings](Ast const& source, NodeIndex child, ReadMode child_mode) {
            return read_expression(store, source, child, child_mode, strings);
        })};

    auto latches{s7::read<VirtualArray<LatchDefinition>>(ast, args[1], mode)};

    auto timers{s7::read<std::uint32_t>(ast, args[2], mode)};

    auto groups{s7::read<VirtualArray<SpawnGroupDefinition>>(ast, args[3], mode, strings)};

    auto initial{read_effects<VirtualArray<EffectRef>>(store, ast, args[4], mode)};

    auto rules{s7::read_vector<EventRule, VirtualArray<EventRule>>(
        ast, args[5], mode, [&store](Ast const& source, NodeIndex child, ReadMode child_mode) {
            return read_rule(store, source, child, child_mode);
        })};

    return LogicDefinition{.payloads = std::move(store),
                           .expressions = std::move(expressions),
                           .latches = std::move(latches),
                           .timer_count = timers,
                           .spawn_groups = std::move(groups),
                           .initial_effects = std::move(initial),
                           .rules = std::move(rules)};
}
}
