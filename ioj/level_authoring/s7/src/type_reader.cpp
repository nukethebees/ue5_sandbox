#include <ioj/expected.h>
#include <ioj/levels/authoring/input_readers.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/s7/record_reader.h>
#include <ioj/virtual_array.h>

#include <array>
#include <format>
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
        return s7::read<Payload>(ast, node, path, mode).transform([this](Payload value) {
            return store.add(std::move(value));
        });
    }

    LogicPayloadStore& store;
    Ast const& ast;
    NodeIndex node;
    std::string_view path;
    ReadMode mode;
};
}

static auto read_expression(LogicPayloadStore& store,
                            Ast const& ast,
                            NodeIndex node,
                            std::string_view path,
                            ReadMode mode) -> ReadResult<ExpressionRef> {
    auto values{tagged_record(ast, node, path)};
    if (!values) {
        return ioj::err<ReadResult<ExpressionRef>>(std::move(values.error()));
    }

    auto type{try_parse_serialized_expr_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown expression constructor");
    }
    if (is_composite(*type)) {
        if (values->size() != 2) {
            return read_error(
                AstErrorCode::InvalidType, path, "Expected an expression with a list of children");
        }
        auto children{s7::read<std::vector<ExprIndex>>(
            ast, (*values)[1], field_path(path, "children"), mode)};
        if (!children) {
            return ioj::err<ReadResult<ExpressionRef>>(std::move(children.error()));
        }
        auto const add = [&]<typename T>(std::type_identity<T>) {
            return store.add(T{std::move(*children)});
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
    PayloadReader const read{store, ast, node, path, mode};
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
static auto read_effect(LogicPayloadStore& store,
                        Ast const& ast,
                        NodeIndex node,
                        std::string_view path,
                        ReadMode mode) -> ReadResult<EffectRef> {
    auto values{tagged_record(ast, node, path)};
    if (!values) {
        return ioj::err<ReadResult<EffectRef>>(std::move(values.error()));
    }

    auto type{try_parse_serialized_effect_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown effect");
    }
    PayloadReader const read{store, ast, node, path, mode};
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
static auto read_effects(
    LogicPayloadStore& store, Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
    -> ReadResult<Storage> {
    return s7::read_vector<EffectRef, Storage>(
        ast,
        node,
        path,
        mode,
        [&store](
            Ast const& source, NodeIndex child, std::string_view child_path, ReadMode child_mode) {
            return read_effect(store, source, child, child_path, child_mode);
        });
}

template <>
struct TypeReader<SpawnGroupDefinition> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<SpawnGroupDefinition> {
        auto fields{s7::read<std::array<RawNode, 2>>(ast, node, path, mode)};
        if (!fields) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(fields.error()));
        }
        auto name{read_symbol(ast, (*fields)[0].index, field_path(path, "name"))};
        auto entities{s7::read<VirtualArray<EntityId>>(
            ast, (*fields)[1].index, field_path(path, "entities"), mode)};
        if (!name) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(name.error()));
        }
        if (!entities) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(entities.error()));
        }
        return ioj::ok<ReadResult<SpawnGroupDefinition>>(std::move(*name), std::move(*entities));
    }
};
static auto read_rule(LogicPayloadStore& store,
                      Ast const& ast,
                      NodeIndex node,
                      std::string_view path,
                      ReadMode mode) -> ReadResult<EventRule> {
    auto fields{s7::read<std::array<RawNode, 2>>(ast, node, path, mode)};
    if (!fields) {
        return ioj::err<ReadResult<EventRule>>(std::move(fields.error()));
    }
    auto when{s7::read<ExprIndex>(ast, (*fields)[0].index, field_path(path, "when"), mode)};
    auto effects{read_effects(store, ast, (*fields)[1].index, field_path(path, "effects"), mode)};
    if (!when) {
        return ioj::err<ReadResult<EventRule>>(std::move(when.error()));
    }
    if (!effects) {
        return ioj::err<ReadResult<EventRule>>(std::move(effects.error()));
    }
    return ioj::ok<ReadResult<EventRule>>(*when, std::move(*effects));
}

template <>
struct TypeReader<LatchDefinition> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<LatchDefinition> {
        auto fields{s7::read<std::array<RawNode, 2>>(ast, node, path, mode)};
        if (!fields) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(fields.error()));
        }
        auto when{s7::read<ExprIndex>(ast, (*fields)[0].index, field_path(path, "when"), mode)};
        auto value{s7::read<ExprIndex>(ast, (*fields)[1].index, field_path(path, "value"), mode)};
        if (!when) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(when.error()));
        }
        if (!value) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(value.error()));
        }
        return ioj::ok<ReadResult<LatchDefinition>>(*when, *value);
    }
};
auto TypeReader<levels::LogicDefinition>::read(Ast const& ast,
                                               NodeIndex node,
                                               std::string_view path,
                                               ReadMode mode)
    -> ReadResult<levels::LogicDefinition> {
    using namespace levels;
    auto const propagate_error = [](auto& result) {
        return ioj::err<ReadResult<levels::LogicDefinition>>(std::move(result.error()));
    };

    auto args{record_slots(ast, node, "logic", path, 6)};
    if (!args) {
        return propagate_error(args);
    }
    LogicPayloadStore store;
    auto expressions{s7::read_vector<ExpressionRef, VirtualArray<ExpressionRef>>(
        ast,
        (*args)[0],
        field_path(path, "expressions"),
        mode,
        [&store](
            Ast const& source, NodeIndex child, std::string_view child_path, ReadMode child_mode) {
            return read_expression(store, source, child, child_path, child_mode);
        })};
    if (!expressions) {
        return propagate_error(expressions);
    }

    auto latches{s7::read<VirtualArray<LatchDefinition>>(
        ast, (*args)[1], field_path(path, "latches"), mode)};
    if (!latches) {
        return propagate_error(latches);
    }

    auto timers{s7::read<std::uint32_t>(ast, (*args)[2], field_path(path, "timer-count"), mode)};
    if (!timers) {
        return propagate_error(timers);
    }

    auto groups{s7::read<VirtualArray<SpawnGroupDefinition>>(
        ast, (*args)[3], field_path(path, "spawn-groups"), mode)};
    if (!groups) {
        return propagate_error(groups);
    }

    auto initial{read_effects<VirtualArray<EffectRef>>(
        store, ast, (*args)[4], field_path(path, "initial-effects"), mode)};
    if (!initial) {
        return propagate_error(initial);
    }

    auto rules{s7::read_vector<EventRule, VirtualArray<EventRule>>(
        ast,
        (*args)[5],
        field_path(path, "rules"),
        mode,
        [&store](
            Ast const& source, NodeIndex child, std::string_view child_path, ReadMode child_mode) {
            return read_rule(store, source, child, child_path, child_mode);
        })};
    if (!rules) {
        return propagate_error(rules);
    }

    return LogicDefinition{.payloads = std::move(store),
                           .expressions = std::move(*expressions),
                           .latches = std::move(*latches),
                           .timer_count = *timers,
                           .spawn_groups = std::move(*groups),
                           .initial_effects = std::move(*initial),
                           .rules = std::move(*rules)};
}
}
