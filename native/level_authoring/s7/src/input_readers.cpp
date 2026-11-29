#include <ioj/levels/authoring/input_readers.h>

#include <ioj/levels/logic_payload_store.h>
#include <ioj/levels/logic_payloads_reader.h>

#include <array>
#include <format>
#include <utility>
namespace ioj::s7 {
using namespace levels;

template <typename Payload>
auto read_payload(LogicPayloadStore& store,
                  Reader const& reader,
                  NodeIndex node,
                  std::string_view path) {
    return s7::read<Payload>(reader, node, path).transform([&store](Payload value) {
        return store.add(std::move(value));
    });
}

static auto read_expression(LogicPayloadStore& store,
                            Reader const& reader,
                            NodeIndex node,
                            std::string_view path) -> ReadResult<ExpressionRef> {
    auto values{reader.list(node, path)};
    if (!values) {
        return ReadResult<ExpressionRef>{std::unexpect, std::move(values.error())};
    }
    auto const& ast{reader.ast()};
    if (values->empty() || ast.node(values->front()).kind != NodeKind::Keyword) {
        return read_error(AstErrorCode::ExpectedRecord, path, "Expected an expression record");
    }
    auto type{try_parse_serialized_expr_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown expression constructor");
    }
    if (is_composite(*type)) {
        std::vector<ExprIndex> children;
        for (auto child : values->subspan(1)) {
            auto index{s7::read<ExprIndex>(
                reader, child, std::format("{}.children[{}]", path, children.size()))};
            if (!index) {
                return ReadResult<ExpressionRef>{std::unexpect, std::move(index.error())};
            }
            children.push_back(*index);
        }
        switch (*type) {
            case ExprKind::All:
                return store.add(AllExpr{std::move(children)});
            case ExprKind::Any:
                return store.add(AnyExpr{std::move(children)});
            case ExprKind::Not:
                return store.add(NotExpr{std::move(children)});
            case ExprKind::Xor:
                return store.add(XorExpr{std::move(children)});
            default:
                std::unreachable();
        }
    }
    switch (*type) {
        case ExprKind::EntityDestroyed:
            return read_payload<EntityDestroyedExpr>(store, reader, node, path);
        case ExprKind::EntityReachedPosition:
            return read_payload<EntityReachedPositionExpr>(store, reader, node, path);
        case ExprKind::EntityKillsReached:
            return read_payload<EntityKillsReachedExpr>(store, reader, node, path);
        case ExprKind::TimerElapsed:
            return read_payload<TimerElapsedExpr>(store, reader, node, path);
        case ExprKind::LatchedTrue:
            return read_payload<LatchedTrueExpr>(store, reader, node, path);
        case ExprKind::LatchedFalse:
            return read_payload<LatchedFalseExpr>(store, reader, node, path);
        default:
            std::unreachable();
    }
}
static auto read_effect(LogicPayloadStore& store,
                        Reader const& reader,
                        NodeIndex node,
                        std::string_view path) -> ReadResult<EffectRef> {
    auto values{reader.list(node, path)};
    if (!values) {
        return ReadResult<EffectRef>{std::unexpect, std::move(values.error())};
    }
    auto const& ast{reader.ast()};
    if (values->empty() || ast.node(values->front()).kind != NodeKind::Keyword) {
        return read_error(AstErrorCode::ExpectedRecord, path, "Expected an effect");
    }
    auto type{try_parse_serialized_effect_kind(ast.text(values->front()))};
    if (!type) {
        return read_error(AstErrorCode::UnknownSymbol, path, "Unknown effect");
    }
    switch (*type) {
        case EffectKind::Win:
            return read_payload<WinEffect>(store, reader, node, path);
        case EffectKind::ChangePoints:
            return read_payload<ChangePointsEffect>(store, reader, node, path);
        case EffectKind::Stop:
            return read_payload<StopEffect>(store, reader, node, path);
        case EffectKind::Spawn:
            return read_payload<SpawnEffect>(store, reader, node, path);
        case EffectKind::StartTimer:
            return read_payload<StartTimerEffect>(store, reader, node, path);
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
            return ReadResult<SpawnGroupDefinition>{std::unexpect, std::move(fields.error())};
        }
        auto name{reader.symbol((*fields)[0].index, field_path(path, "name"))};
        auto entities{s7::read<std::vector<EntityId>>(
            reader, (*fields)[1].index, field_path(path, "entities"))};
        if (!name) {
            return ReadResult<SpawnGroupDefinition>{std::unexpect, std::move(name.error())};
        }
        if (!entities) {
            return ReadResult<SpawnGroupDefinition>{std::unexpect, std::move(entities.error())};
        }
        return ReadResult<SpawnGroupDefinition>{
            std::in_place, std::move(*name), std::move(*entities)};
    }
};
static auto
    read_rule(LogicPayloadStore& store, Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<EventRule> {
    auto fields{s7::read<std::array<RawNode, 2>>(reader, node, path)};
    if (!fields) {
        return ReadResult<EventRule>{std::unexpect, std::move(fields.error())};
    }
    auto when{s7::read<ExprIndex>(reader, (*fields)[0].index, field_path(path, "when"))};
    auto effects{read_effects(store, reader, (*fields)[1].index, field_path(path, "effects"))};
    if (!when) {
        return ReadResult<EventRule>{std::unexpect, std::move(when.error())};
    }
    if (!effects) {
        return ReadResult<EventRule>{std::unexpect, std::move(effects.error())};
    }
    return ReadResult<EventRule>{std::in_place, *when, std::move(*effects)};
}

template <>
struct TypeReader<LatchDefinition> {
    static auto read(Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<LatchDefinition> {
        auto fields{s7::read<std::array<RawNode, 2>>(reader, node, path)};
        if (!fields) {
            return ReadResult<LatchDefinition>{std::unexpect, std::move(fields.error())};
        }
        auto when{s7::read<ExprIndex>(reader, (*fields)[0].index, field_path(path, "when"))};
        auto value{s7::read<ExprIndex>(reader, (*fields)[1].index, field_path(path, "value"))};
        if (!when) {
            return ReadResult<LatchDefinition>{std::unexpect, std::move(when.error())};
        }
        if (!value) {
            return ReadResult<LatchDefinition>{std::unexpect, std::move(value.error())};
        }
        return ReadResult<LatchDefinition>{std::in_place, *when, *value};
    }
};
auto TypeReader<levels::LogicDefinition>::read(Reader const& reader,
                                               NodeIndex node,
                                               std::string_view path)
    -> ReadResult<levels::LogicDefinition> {
    using namespace levels;
    auto args{positional_arguments(reader, node, "logic", path, 6)};
    if (!args) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(args.error())};
    }
    LogicPayloadStore store;
    auto expressions{s7::read_vector<ExpressionRef>(
        reader,
        (*args)[0],
        field_path(path, "expressions"),
        [&store](Reader const& source, NodeIndex child, std::string_view child_path) {
            return read_expression(store, source, child, child_path);
        })};
    auto latches{
        s7::read<std::vector<LatchDefinition>>(reader, (*args)[1], field_path(path, "latches"))};
    auto timers{s7::read<std::uint32_t>(reader, (*args)[2], field_path(path, "timer-count"))};
    auto groups{s7::read<std::vector<SpawnGroupDefinition>>(
        reader, (*args)[3], field_path(path, "spawn-groups"))};
    auto initial{read_effects(store, reader, (*args)[4], field_path(path, "initial-effects"))};
    auto rules{s7::read_vector<EventRule>(
        reader,
        (*args)[5],
        field_path(path, "rules"),
        [&store](Reader const& source, NodeIndex child, std::string_view child_path) {
            return read_rule(store, source, child, child_path);
        })};
    if (!expressions) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(expressions.error())};
    }
    if (!latches) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(latches.error())};
    }
    if (!timers) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(timers.error())};
    }
    if (!groups) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(groups.error())};
    }
    if (!initial) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(initial.error())};
    }
    if (!rules) {
        return ReadResult<levels::LogicDefinition>{std::unexpect, std::move(rules.error())};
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
