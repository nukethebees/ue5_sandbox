#include <ioj/levels/authoring/input_readers.h>

#include <ioj/expected.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/s7/record_reader.h>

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
        return s7::read<Payload>(reader, node, path).transform([this](Payload value) {
            return store.add(std::move(value));
        });
    }

    LogicPayloadStore& store;
    Reader const& reader;
    NodeIndex node;
    std::string_view path;
};
}

static auto read_expression(LogicPayloadStore& store,
                            Reader const& reader,
                            NodeIndex node,
                            std::string_view path) -> ReadResult<ExpressionRef> {
    auto values{tagged_record(reader, node, path)};
    if (!values) {
        return ioj::err<ReadResult<ExpressionRef>>(std::move(values.error()));
    }
    auto const& ast{reader.ast()};
    auto type{try_parse_serialized_expr_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown expression constructor");
    }
    if (is_composite(*type)) {
        if (values->size() != 2) {
            return read_error(
                AstErrorCode::InvalidType, path, "Expected an expression with a list of children");
        }
        auto children{
            s7::read<std::vector<ExprIndex>>(reader, (*values)[1], field_path(path, "children"))};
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
    PayloadReader const read{store, reader, node, path};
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
                        Reader const& reader,
                        NodeIndex node,
                        std::string_view path) -> ReadResult<EffectRef> {
    auto values{tagged_record(reader, node, path)};
    if (!values) {
        return ioj::err<ReadResult<EffectRef>>(std::move(values.error()));
    }
    auto const& ast{reader.ast()};
    auto type{try_parse_serialized_effect_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown effect");
    }
    PayloadReader const read{store, reader, node, path};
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

static auto read_effects(LogicPayloadStore& store,
                         Reader const& reader,
                         NodeIndex node,
                         std::string_view path) -> ReadResult<std::vector<EffectRef>> {
    return s7::read_vector<EffectRef>(
        reader,
        node,
        path,
        [&store](Reader const& source, NodeIndex child, std::string_view child_path) {
            return read_effect(store, source, child, child_path);
        });
}

template <>
struct TypeReader<SpawnGroupDefinition> {
    static auto read(Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<SpawnGroupDefinition> {
        auto fields{s7::read<std::array<RawNode, 2>>(reader, node, path)};
        if (!fields) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(fields.error()));
        }
        auto name{reader.symbol((*fields)[0].index, field_path(path, "name"))};
        auto entities{s7::read<std::vector<EntityId>>(
            reader, (*fields)[1].index, field_path(path, "entities"))};
        if (!name) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(name.error()));
        }
        if (!entities) {
            return ioj::err<ReadResult<SpawnGroupDefinition>>(std::move(entities.error()));
        }
        return ioj::ok<ReadResult<SpawnGroupDefinition>>(std::move(*name), std::move(*entities));
    }
};
static auto
    read_rule(LogicPayloadStore& store, Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<EventRule> {
    auto fields{s7::read<std::array<RawNode, 2>>(reader, node, path)};
    if (!fields) {
        return ioj::err<ReadResult<EventRule>>(std::move(fields.error()));
    }
    auto when{s7::read<ExprIndex>(reader, (*fields)[0].index, field_path(path, "when"))};
    auto effects{read_effects(store, reader, (*fields)[1].index, field_path(path, "effects"))};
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
    static auto read(Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<LatchDefinition> {
        auto fields{s7::read<std::array<RawNode, 2>>(reader, node, path)};
        if (!fields) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(fields.error()));
        }
        auto when{s7::read<ExprIndex>(reader, (*fields)[0].index, field_path(path, "when"))};
        auto value{s7::read<ExprIndex>(reader, (*fields)[1].index, field_path(path, "value"))};
        if (!when) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(when.error()));
        }
        if (!value) {
            return ioj::err<ReadResult<LatchDefinition>>(std::move(value.error()));
        }
        return ioj::ok<ReadResult<LatchDefinition>>(*when, *value);
    }
};
auto TypeReader<levels::LogicDefinition>::read(Reader const& reader,
                                               NodeIndex node,
                                               std::string_view path)
    -> ReadResult<levels::LogicDefinition> {
    using namespace levels;
    auto const propagate_error = [](auto& result) {
        return ioj::err<ReadResult<levels::LogicDefinition>>(std::move(result.error()));
    };

    auto args{record_slots(reader, node, "logic", path, 6)};
    if (!args) {
        return propagate_error(args);
    }
    LogicPayloadStore store;
    auto expressions{s7::read_vector<ExpressionRef>(
        reader,
        (*args)[0],
        field_path(path, "expressions"),
        [&store](Reader const& source, NodeIndex child, std::string_view child_path) {
            return read_expression(store, source, child, child_path);
        })};
    if (!expressions) {
        return propagate_error(expressions);
    }

    auto latches{
        s7::read<std::vector<LatchDefinition>>(reader, (*args)[1], field_path(path, "latches"))};
    if (!latches) {
        return propagate_error(latches);
    }

    auto timers{s7::read<std::uint32_t>(reader, (*args)[2], field_path(path, "timer-count"))};
    if (!timers) {
        return propagate_error(timers);
    }

    auto groups{s7::read<std::vector<SpawnGroupDefinition>>(
        reader, (*args)[3], field_path(path, "spawn-groups"))};
    if (!groups) {
        return propagate_error(groups);
    }

    auto initial{read_effects(store, reader, (*args)[4], field_path(path, "initial-effects"))};
    if (!initial) {
        return propagate_error(initial);
    }

    auto rules{s7::read_vector<EventRule>(
        reader,
        (*args)[5],
        field_path(path, "rules"),
        [&store](Reader const& source, NodeIndex child, std::string_view child_path) {
            return read_rule(store, source, child, child_path);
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
