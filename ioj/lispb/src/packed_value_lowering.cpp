#include "declaration_emission.h"
#include "enum_group_predicates.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/member_initializers.h>
#include <lispb/cpp/switches.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/integer_scalars.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

auto composite(TypeKind kind) -> bool {
    return kind == TypeKind::Record || kind == TypeKind::TaggedUnion;
}

class PackedEmitter : public CppIRBuilder {
  public:
    PackedEmitter(LoweringContext& ctx, TypeId type)
        : CppIRBuilder{ctx.ir}
        , context_{ctx}
        , graph_{ctx.graph}
        , type_{type}
        , name_{pascal_case(ctx.text(graph_.name(type)))} {}

    auto emit() -> ErrorOr<Nodes> {
        using Result = ErrorOr<Nodes>;
        auto const bits{graph_.bit_width(type_)};
        auto const storage_type{std_types().integer(storage_bits(bits))};
        auto const invalid{record_invalid(type_)};
        auto const descriptor{template_type(named_type("ioj::PackedStorage",
                                                       NameOrigin::global,
                                                       {store_text("ioj/packed_value.h")}),
                                            {storage_type, intern_type(std::to_string(bits))})};
        auto const initial{invalid ? "{" + std::to_string(*invalid) + "ULL}" : "{}"};
        auto const storage{compose_type({{.type = descriptor}, {.text = text(initial)}})};
        auto const base{template_type(named_type("ioj::PackedValueBase",
                                                 NameOrigin::global,
                                                 {store_text("ioj/packed_value.h")}),
                                      {type(name_), storage})};

        metadata_.push_back(using_declaration(text("Base"), base));
        metadata_.push_back(using_declaration(
            text("packed_integer_tag"),
            named_type(scalar_owner() ? "ioj::packed::ScalarTag" : "ioj::packed::IntegerTag",
                       NameOrigin::global,
                       {store_text("ioj/packed_value.h")})));
        if (invalid) {
            constant("invalid_value",
                     type("storage_type"),
                     member_access(named("storage"), "default_raw_value"));
        }

        Predicate validity;
        ASSIGN_OR_RETURN(validity,
                         scalar_owner() ? field(type_, "value", 0, {}, true, false)
                                        : fields(type_, "", 0, {}, true));
        if (validity) {
            auto const base_valid{call(scope_name(type("Base"), "is_valid"), {})};
            functions_.push_back(emit_function("is_valid",
                                               std_types().bool_,
                                               FunctionReceiver::const_,
                                               {},
                                               {return_stmt(*all({base_valid, validity}))}));
        }

        if (type_.kind() == K::Record) {
            if (auto const key{graph_.records().accessor_enum[type_.record().value()]}) {
                auto const enumeration{context_.resolve(*key)};
                enum_accessor(enumeration, false);
                enum_accessor(enumeration, true);
            }
        }

        constructors_.push_back(default_constructor(invalid.has_value() || !contains_union(type_)));
        std::vector<std::size_t> selection;
        if (!factories(type_, "", selection)) {
            constructor("", selection);
        }
        comparison(!scalar_owner() ||
                   !graph_.integer_scalars().signedness[type_.integer_scalar().value()]);

        Nodes members{access()};
        members.append_range(metadata_);
        members.append_range(constructors_);
        members.append_range(operators_);
        members.append_range(functions_);
        members.append_range(lower_posts(context_, type_));

        auto const record{add_record({.name = name(name_), .children = members, .bases = {base}})};
        std::vector<StringId> inherited;
        for (auto const symbol : {"storage_type",
                                  "storage",
                                  "raw_value",
                                  "from_raw",
                                  "from_canonical_raw",
                                  "is_valid",
                                  "extract",
                                  "insert",
                                  "value_"}) {
            inherited.push_back(text(symbol));
        }
        context_.ir.set_scope_bindings(record, inherited);
        return Nodes{
            record,
            static_assertion(external_template_call(
                "ioj::valid_packed_value_layout", "ioj/packed_value.h", {type(name_)}, {}))};
    }

  private:
    using K = TypeKind;
    using Predicate = std::optional<Expr>;

    auto scalar_owner() const -> bool { return type_.kind() == K::IntegerScalar; }
    auto path(std::string const& prefix, std::uint32_t id) const -> std::string {
        return prefix + snake_case(context_.text(graph_.records().member_name[id]));
    }
    auto case_path(std::string const& prefix, std::uint32_t value) const -> std::string {
        return prefix + snake_case(context_.text(graph_.enums().enumerator_name[value]));
    }
    auto record_invalid(TypeId logical) const -> std::optional<std::uint64_t> {
        return logical.kind() == K::Record
                 ? graph_.records().invalid_value[logical.record().value()]
                 : std::nullopt;
    }
    auto contains_union(TypeId logical) const -> bool {
        if (logical.kind() != K::Record) {
            return logical.kind() == K::TaggedUnion;
        }
        return std::ranges::any_of(graph_.records().members(logical), [&](std::uint32_t id) {
            return contains_union(graph_.records().member_type[id]);
        });
    }
    auto typed(TypeId logical, bool payload) const -> bool {
        return (payload || composite(logical.kind())) &&
               context_.output.packed_owner(graph_, logical);
    }

    auto value_type(TypeId logical, bool payload = false) -> CppTypeId {
        if (typed(logical, payload) || logical == TypeId::make_boolean() ||
            context_.output.mapped(logical) ||
            (logical.kind() == K::Enumeration && context_.output.owner(logical) != HeaderId{})) {
            return context_.resolve(logical);
        }
        if (composite(logical.kind())) {
            return type("storage_type");
        }
        return std_types().integer(
            graph_.bit_width(logical),
            logical.kind() == K::IntegerScalar &&
                graph_.integer_scalars().signedness[logical.integer_scalar().value()]);
    }

    auto text(std::string_view value) -> StringId { return store_text(value); }

    auto type(std::string_view value, NameOrigin origin = NameOrigin::enclosing) -> CppTypeId {
        return named_type(value, origin);
    }

    auto integer(PackedIntegerValue value) -> Expr {
        return value.negative ? literal(packed_integer_as_signed(value)) : literal(value.magnitude);
    }

    auto value() -> Expr { return named("value"); }

    auto external(std::string_view name, std::string_view header) -> Syntax {
        return type_reference(named_type(name, NameOrigin::global, {store_text(header)}));
    }

    auto invoke(std::string_view name, std::initializer_list<Syntax> args = {}) -> Expr {
        return call(this->name(name), args);
    }

    auto external_template_call(std::string_view name,
                                std::string_view header,
                                std::initializer_list<CppTypeId> types,
                                std::initializer_list<Syntax> args) -> Expr {
        std::vector<Syntax> arguments;

        for (auto const item : types) {
            arguments.push_back(type_reference(item));
        }

        return template_call(external(name, header), arguments, args);
    }

    auto extract(std::string const& field, std::optional<Expr> source = {}) -> Expr {
        return source ? external_template_call("ioj::packed_extract",
                                               "ioj/packed_value.h",
                                               {descriptor_type(field)},
                                               {*source})
                      : template_call(
                            this->name("extract"), {type_reference(descriptor_type(field))}, {});
    }

    auto insert_member(std::string const& field, Expr source, std::optional<Expr> target = {})
        -> NodeId {
        return expr_stmt(template_call(target ? member_access(*target, "insert") : named("insert"),
                                       {type_reference(descriptor_type(field))},
                                       {source}));
    }

    auto pack(std::string const& field, Expr source) -> Expr {
        return external_template_call(
            "ioj::packed_pack", "ioj/packed_value.h", {descriptor_type(field)}, {source});
    }

    auto descriptor_type(std::string const& name) -> CppTypeId {
        return decltype_type(named(name));
    }

    auto cast(CppTypeId target, Expr source) -> Expr { return static_cast_expr(target, source); }

    auto cast(std::string const& target, Expr source) -> Expr {
        return static_cast_expr(type(target), source);
    }

    auto all(std::span<Predicate const> predicates) -> Predicate {
        Predicate result;

        for (auto const predicate : predicates) {
            if (predicate) {
                result =
                    result ? binary(BinaryOperator::LogicalAnd, *result, *predicate) : *predicate;
            }
        }

        return result;
    }

    auto all(std::initializer_list<Predicate> predicates) -> Predicate {
        return all(std::span<Predicate const>{predicates});
    }

    auto any(std::span<Predicate const> predicates) -> Predicate {
        Predicate result;

        for (auto const predicate : predicates) {
            if (!predicate) {
                return {};
            }

            result = result ? binary(BinaryOperator::LogicalOr, *result, *predicate) : *predicate;
        }

        return result.value_or(literal(false));
    }

    auto boolean(Predicate predicate) -> Expr { return predicate.value_or(literal(true)); }
    void assert_if(Nodes& body, Predicate predicate) {
        if (predicate) {
            body.push_back(assertion(*predicate));
        }
    }

    void constant(std::string const& name, CppTypeId target, Syntax initializer) {
        metadata_.push_back(constexpr_member(target, text(name), initializer));
    }

    auto packed_field_type(CppTypeId decoded, std::uint32_t offset, std::string_view bits)
        -> CppTypeId {
        auto const packed{
            named_type("ioj::PackedField", NameOrigin::global, {store_text("ioj/packed_value.h")})};
        return template_type(packed,
                             {type("storage_type"),
                              decoded,
                              intern_type(std::to_string(offset)),
                              intern_type(bits)});
    }

    void field_layout(std::string const& name,
                      TypeId logical,
                      std::uint32_t bits,
                      CppTypeId decoded,
                      std::uint32_t offset,
                      bool raw_bits) {

        std::optional<PackedIntegerValue> minimum;
        std::optional<PackedIntegerValue> maximum;
        bool signedness{};

        if (logical.kind() == TypeKind::IntegerScalar) {
            auto const row{logical.integer_scalar().value()};
            minimum = graph_.integer_scalars().minimum_value[row];
            maximum = graph_.integer_scalars().maximum_value[row];
            signedness = graph_.integer_scalars().signedness[row] != 0;
        } else if (logical.kind() == TypeKind::Enumeration) {
            if (context_.output.representation(logical).type == CppTypeId{}) {
                if (auto const range{graph_.enums().contiguous[logical.enumeration().value()]}) {
                    minimum = PackedIntegerValue{range->min};
                    maximum = PackedIntegerValue{range->max};
                }
            }
        }

        auto initializer{init_list({})};
        auto const [physical_min, physical_max]{integer_range(bits, signedness)};
        auto const lower{minimum.value_or(physical_min)};
        auto const upper{maximum.value_or(physical_max)};
        if (!raw_bits && (lower != physical_min || upper != physical_max)) {
            initializer = init_list(
                {init_list({cast(decoded, integer(lower)), cast(decoded, integer(upper))})});
        }

        auto const width{logical == type_ && !composite(type_.kind()) ? "storage.encoded_bits"
                                                                      : std::to_string(bits)};
        constant(name, packed_field_type(decoded, offset, width), initializer);
    }

    auto range_bound(std::string const& layout, std::string_view bound) -> Expr {
        return member_access(member_access(named(layout), "range"), bound);
    }

    auto const_parameter(CppTypeId alias, std::string_view name) -> FunctionParameterId {
        return parameter(decorate_type(alias, "", " const"), name);
    }

    auto emit_function(std::string const& name,
                       CppTypeId result,
                       FunctionReceiver receiver,
                       std::span<FunctionParameterId const> parameters,
                       Nodes const& body) -> NodeId {
        FunctionFlags flags;
        flags.set_is_constexpr(true);
        flags.set_is_nodiscard(result != std_types().void_);

        return add_function({
            .name = this->name(name),
            .return_type = result,
            .parameters = {parameters.begin(), parameters.end()},
            .implementation = {.kind = FunctionImplementationKind::body, .body = body},
            .exception_kind = FunctionExceptionKind::noexcept_,
            .receiver = receiver,
            .flags = flags,
        });
    }

    auto emit_function(std::string const& name,
                       CppTypeId result,
                       FunctionReceiver receiver,
                       std::initializer_list<FunctionParameterId> parameters,
                       Nodes const& body) -> NodeId {
        return emit_function(
            name, result, receiver, std::span<FunctionParameterId const>{parameters}, body);
    }

    auto emit_function(std::string const& name,
                       std::string const& result,
                       FunctionReceiver receiver,
                       std::span<FunctionParameterId const> parameters,
                       Nodes const& body) -> NodeId {
        return emit_function(name, type(result), receiver, parameters, body);
    }

    void enum_accessor(CppTypeId enumeration, bool setter) {
        std::vector<SwitchCase> cases;
        for (auto member : graph_.records().members(type_)) {
            auto const key{graph_.records().member_accessor_key[member]};
            if (!key.value) {
                continue;
            }
            auto const field{snake_case(context_.text(graph_.records().member_name[member]))};
            auto const access{setter ? invoke("set_" + field, {named("value")}) : invoke(field)};
            cases.push_back({scope_member(enumeration, pascal_case(context_.text(key))),
                             save_nodes({return_stmt(access)}),
                             false});
        }

        cases.push_back(
            {Expr{},
             save_nodes({assertion(binary(BinaryOperator::LogicalAnd,
                                          literal(false),
                                          string_literal("Unmapped enum accessor key"))),
                         expr_stmt(call(std_types().unreachable))}),
             false});
        std::vector<FunctionParameterId> parameters{parameter(enumeration, "key")};
        if (setter) {
            parameters.push_back(parameter(std_types().bool_, "value"));
        }
        functions_.push_back(
            emit_function(setter ? "set" : "get",
                          setter ? std_types().void_ : std_types().bool_,
                          setter ? FunctionReceiver::unqualified : FunctionReceiver::const_,
                          parameters,
                          {switch_stmt(named("key"), cases)}));
    }

    auto default_constructor(bool available) -> NodeId {
        FunctionDefinition const fn{
            .name = this->name(text(name_)),
            .kind = FunctionKind::constructor,
            .implementation = {.kind = available ? FunctionImplementationKind::defaulted
                                                 : FunctionImplementationKind::deleted},
            .exception_kind = FunctionExceptionKind::noexcept_,
            .flags = FunctionDefinition::constexpr_function};
        return add_function(fn);
    }

    void comparison(bool defaulted) {
        auto const owner{decorate_type(type(name_), "", " const&")};

        for (auto const equality : {false, true}) {
            if (equality && defaulted) {
                continue;
            }

            auto const decoded{!defaulted && !equality};
            FunctionDefinition const fn{
                .name = this->name(equality ? "operator==" : "operator<=>"),
                .return_type =
                    equality ? std_types().bool_ : intern_type("auto", {store_text("compare")}),
                .parameters = {parameter(owner, decoded ? "other" : "")},
                .implementation =
                    decoded ? FunctionImplementation{.kind = FunctionImplementationKind::body,
                                                     .body = {return_stmt(binary(
                                                         BinaryOperator::ThreeWay,
                                                         invoke("value"),
                                                         member_call(named("other"), "value")))}}
                            : FunctionImplementation{.kind = FunctionImplementationKind::defaulted},
                .exception_kind = FunctionExceptionKind::noexcept_,
                .receiver = FunctionReceiver::const_,
                .flags = FunctionDefinition::nodiscard_constexpr};
            operators_.push_back(add_function(fn));
        }
    }

    auto scalar_domain(TypeId scalar,
                       std::uint32_t bits,
                       Expr expression,
                       std::string const& prefix,
                       CppTypeId decoded) -> Predicate {
        auto const qualify = [&](std::string_view suffix) {
            return prefix.empty() ? std::string{suffix} : std::format("{}_{}", prefix, suffix);
        };

        auto const layout{prefix.empty() ? "value_layout" : prefix + "_layout"};
        if (scalar.kind() == TypeKind::IntegerScalar) {
            auto const& scalars{graph_.integer_scalars()};
            auto const row{scalar.integer_scalar().value()};
            auto const signedness{scalars.signedness[row] != 0};

            auto const mapped{context_.output.mapped(scalar)
                                  ? fixed_width_integer(context_.spelling(scalar))
                                  : std::nullopt};
            auto const width{mapped ? static_cast<std::uint32_t>(bit_count(mapped->type.width()))
                                    : storage_bits(bits)};
            auto const [representable_minimum,
                        representable_maximum]{integer_range(width, signedness)};
            auto const minimum{scalars.minimum_value[row]};
            auto const maximum{scalars.maximum_value[row]};

            if (scalars.covers_encoding[row]) {
                return {};
            }

            std::vector<Predicate> bounds;
            if (representable_minimum < minimum) {
                bounds.push_back(
                    binary(BinaryOperator::GreaterEqual, expression, range_bound(layout, "min")));
            }

            if (maximum < representable_maximum) {
                bounds.push_back(
                    binary(BinaryOperator::LessEqual, expression, range_bound(layout, "max")));
            }

            std::vector<Predicate> alternatives{all(bounds)};

            for (auto const& code : scalars.named_codes[row]) {
                if (code.value < minimum || code.value > maximum) {
                    auto const name{qualify(snake_case(context_.text(code.name)))};
                    alternatives.push_back(binary(BinaryOperator::Equal, expression, named(name)));
                }
            }

            return any(alternatives);
        }

        switch (scalar.kind()) {
            case TypeKind::Enumeration: {
                auto const& domains{graph_.enums()};
                auto const enumeration{scalar};
                if (auto const range{domains.contiguous[enumeration.enumeration().value()]}) {
                    std::vector<Predicate> checks;
                    if (range->min != 0) {
                        checks.push_back(binary(
                            BinaryOperator::GreaterEqual, expression, range_bound(layout, "min")));
                    }

                    if (range->max != integer_mask(storage_bits(bits))) {
                        checks.push_back(binary(
                            BinaryOperator::LessEqual, expression, range_bound(layout, "max")));
                    }

                    return all(checks);
                }

                auto const enumerators{domains.values(enumeration)};
                std::vector<Predicate> checks;
                for (auto const id : enumerators) {
                    auto const enumerator{pascal_case(context_.text(domains.enumerator_name[id]))};
                    auto const projected{context_.output.representation(scalar).type !=
                                         CppTypeId{}};
                    auto const enumerator_value{
                        projected ? scope_member(decoded, enumerator)
                                  : cast(decoded, integer(domains.enumerator_code[id]))};
                    checks.push_back(binary(BinaryOperator::Equal, expression, enumerator_value));
                }

                return any(checks);
            }
            default:
                return {};
        }
    }

    auto needs_check(TypeId logical) const -> bool {
        if (logical == TypeId::make_boolean()) {
            return false;
        }
        auto const bits{graph_.bit_width(logical)};
        if (bits != storage_bits(bits)) {
            return true;
        }
        if (logical.kind() == K::IntegerScalar) {
            if (context_.output.mapped(logical)) {
                auto const mapped{fixed_width_integer(context_.spelling(logical))};
                if (mapped && static_cast<std::uint32_t>(bit_count(mapped->type.width())) > bits) {
                    return true;
                }
            }
            return !graph_.integer_scalars().covers_encoding[logical.integer_scalar().value()];
        }
        assert(logical.kind() == K::Enumeration);
        auto const range{graph_.enums().contiguous[logical.enumeration().value()]};
        return !range || range->min != 0 || range->max != integer_mask(bits);
    }

    auto scalar(TypeId logical, std::string const& name, CppTypeId decoded) -> Predicate {
        auto const bits{graph_.bit_width(logical)};
        auto const prefix{scalar_owner() ? "" : name + "_"};
        auto const layout{name + "_layout"};
        if (logical.kind() == K::IntegerScalar) {
            for (auto const& code :
                 graph_.integer_scalars().named_codes[logical.integer_scalar().value()]) {
                constant(prefix + snake_case(context_.text(code.name)),
                         decoded,
                         cast(decoded, integer(code.value)));
            }
        }
        auto const checked{needs_check(logical)};
        if (!checked && !scalar_owner()) {
            return {};
        }

        auto const domain{
            scalar_domain(logical, bits, value(), scalar_owner() ? "" : name, decoded)};
        Predicate width;
        if (checked && !domain) {
            if (logical.kind() == K::Enumeration &&
                context_.output.representation(logical).type != CppTypeId{}) {
                width = binary(BinaryOperator::LessEqual,
                               call(std_types().to_underlying, {value()}),
                               member_access(named(layout), "value_mask"));
            } else if (logical.kind() == K::IntegerScalar &&
                       graph_.integer_scalars().signedness[logical.integer_scalar().value()]) {
                width =
                    binary(BinaryOperator::Equal, extract(layout, pack(layout, value())), value());
            } else {
                width = binary(
                    BinaryOperator::LessEqual, value(), member_access(named(layout), "value_mask"));
            }
        }
        functions_.push_back(emit_function("is_valid_" + name,
                                           std_types().bool_,
                                           FunctionReceiver::static_,
                                           {const_parameter(decoded, checked ? "value" : "")},
                                           {return_stmt(boolean(all({domain, width})))}));
        if (domain) {
            return invoke("is_valid_" + name, {extract(layout)});
        }
        return {};
    }

    auto tag_code(TypeId tag, std::uint32_t id) -> Expr {
        if (context_.output.representation(tag).type != CppTypeId{}) {
            return scope_member(value_type(tag),
                                pascal_case(context_.text(graph_.enums().enumerator_name[id])));
        }
        return cast(value_type(tag), integer(graph_.enums().enumerator_code[id]));
    }

    auto fields(TypeId logical,
                std::string const& prefix,
                std::uint32_t offset,
                Predicate guard,
                bool writable) -> ErrorOr<Predicate> {
        using Result = ErrorOr<Predicate>;
        if (logical.kind() == K::Record) {
            Predicate valid;
            for (auto member : graph_.records().members(logical)) {
                auto const target{graph_.records().member_type[member]};
                auto const check{
                    field(target, path(prefix, member), offset, guard, writable, false)};
                RETURN_IF_ERROR(check);
                valid = all({valid, *check});
                offset += graph_.bit_width(target);
            }
            return valid;
        }

        auto const enumeration{graph_.tagged_unions().tags[logical.tagged_union().value()]};
        auto const name{prefix + "kind"};
        auto const tag_offset{offset + graph_.bit_width(logical) - graph_.bit_width(enumeration)};
        RETURN_IF_ERROR(field(enumeration, name, tag_offset, guard, false, false));

        auto const tag{extract(name + "_layout")};
        auto const values{graph_.enums().values(enumeration)};
        auto const payloads{graph_.tagged_unions().cases(logical)};
        auto const count{payloads.size()};
        auto code = [&](std::uint32_t id) { return graph_.enums().enumerator_code[id]; };
        std::vector<Predicate> cases;
        std::vector<std::uint32_t> group_members;
        Predicate group_unused_zero;
        std::uint32_t group_width{};

        for (std::size_t ordinal{}; ordinal <= count; ++ordinal) {
            auto const at_end{ordinal == count};
            auto const payload{at_end ? std::nullopt : payloads[ordinal]};
            Predicate active;
            Predicate check;
            if (payload) {
                auto const value{values[ordinal]};
                active = binary(BinaryOperator::Equal, tag, tag_code(enumeration, value));
                ASSIGN_OR_RETURN(check,
                                 field(*payload,
                                       case_path(prefix, value),
                                       offset,
                                       all({guard, active}),
                                       false,
                                       true));
            }

            auto const occupied_width{payload ? graph_.bit_width(*payload) : 0u};
            if (!group_members.empty()) {
                if (!at_end && !check && occupied_width == group_width) {
                    group_members.push_back(values[ordinal]);
                    continue;
                }

                std::ranges::sort(group_members, {}, code);
                auto const predicates{enum_group_predicates(
                    context_.ir,
                    tag,
                    std::span<std::uint32_t const>{group_members},
                    [&](auto id) { return tag_code(enumeration, id); },
                    [&](auto left, auto right) { return consecutive(code(left), code(right)); },
                    [&](auto id) { return code(id).magnitude == 0; })};
                auto const group_active{
                    any(std::vector<Predicate>{predicates.begin(), predicates.end()})};
                cases.push_back(all({group_active, group_unused_zero}));
                group_members.clear();
            }

            if (at_end) {
                break;
            }

            auto const unused_offset{offset + occupied_width};
            Predicate unused_zero;
            if (unused_offset < tag_offset) {
                auto const descriptor{
                    packed_field_type(type("storage_type"),
                                      unused_offset,
                                      std::to_string(tag_offset - unused_offset))};
                auto const unused{
                    template_call(this->name("extract"), {type_reference(descriptor)}, {})};
                unused_zero = binary(BinaryOperator::Equal, unused, literal(0));
            }

            if (check) {
                cases.push_back(all({active, unused_zero, check}));
            } else {
                group_members.push_back(values[ordinal]);
                group_unused_zero = unused_zero;
                group_width = occupied_width;
            }
        }

        return any(cases);
    }

    auto field(TypeId logical,
               std::string const& name,
               std::uint32_t offset,
               Predicate guard,
               bool writable,
               bool payload) -> ErrorOr<Predicate> {
        using Result = ErrorOr<Predicate>;
        if (logical.kind() == K::Enumeration &&
            graph_.enums().signedness[logical.enumeration().value()]) {
            return err<Result>(context_.diagnostics
                                   .add<DiagnosticKind::PackedEnumMembersRequireAnUnsignedEncoding>(
                                       {}, context_.text(graph_.name(logical))));
        }

        auto const bits{graph_.bit_width(logical)};
        auto const layout{name + "_layout"};
        auto const object{typed(logical, payload)};
        auto const raw{object || composite(logical.kind())};
        auto decoded{value_type(logical, payload)};
        if (scalar_owner()) {
            metadata_.push_back(using_declaration(text("value_type"), decoded));
            decoded = type("value_type");
        }
        field_layout(layout, logical, bits, raw ? type("storage_type") : decoded, offset, raw);
        Predicate valid;
        auto result{extract(layout)};
        if (object) {
            result = call(scope_name(decoded, "from_raw"),
                          {cast(nested_type(decoded, "storage_type"), result)});
        } else if (!raw) {
            valid = scalar(logical, name, decoded);
        }

        if (!raw || object) {
            Nodes body;
            assert_if(body, guard);
            body.push_back(return_stmt(result));
            functions_.push_back(emit_function(name, decoded, FunctionReceiver::const_, {}, body));
            if (writable) {
                Nodes setter;
                auto const encoded{encode_input(setter, logical, name, value(), object)};
                setter.push_back(insert_member(layout, encoded));
                functions_.push_back(emit_function("set_" + name,
                                                   std_types().void_,
                                                   FunctionReceiver::unqualified,
                                                   {const_parameter(decoded, "value")},
                                                   setter));
            }
        }
        if (object && (payload || logical.kind() == K::TaggedUnion)) {
            if (logical.kind() == K::IntegerScalar &&
                graph_.integer_scalars().covers_encoding[logical.integer_scalar().value()]) {
                return Predicate{};
            }

            return member_call(result, "is_valid");
        }
        if (raw) {
            ASSIGN_OR_RETURN(valid, fields(logical, name + "_", offset, guard, writable));
            if (auto const invalid{record_invalid(logical)};
                invalid && *invalid <= integer_mask(bits)) {
                constant(name + "_invalid_value", type("storage_type"), literal(*invalid));
                valid = all({binary(BinaryOperator::NotEqual,
                                    extract(layout),
                                    named(name + "_invalid_value")),
                             valid});
            }
        }
        return valid;
    }

    auto encode_input(
        Nodes& body, TypeId logical, std::string const& name, Expr argument, bool object) -> Expr {
        if (object) {
            body.push_back(assertion(member_call(argument, "is_valid")));
            return cast("storage_type", member_call(argument, "raw_value"));
        }
        if (needs_check(logical)) {
            body.push_back(assertion(invoke("is_valid_" + name, {argument})));
        }
        return argument;
    }

    auto factories(TypeId logical, std::string const& prefix, std::vector<std::size_t>& selection)
        -> bool {
        bool emitted{};
        if (logical.kind() == K::Record) {
            auto const members{graph_.records().members(logical)};
            auto const count{members.size()};
            for (std::size_t i{}; i < count; ++i) {
                auto const member{members[i]};
                auto const target{graph_.records().member_type[member]};
                if (!composite(target.kind()) || typed(target, false)) {
                    continue;
                }
                selection.push_back(i);
                emitted |= factories(target, path(prefix, member) + "_", selection);
                selection.pop_back();
            }
        } else if (logical.kind() == K::TaggedUnion) {
            auto const cases{graph_.tagged_unions().cases(logical)};
            auto const values{
                graph_.enums().values(graph_.tagged_unions().tags[logical.tagged_union().value()])};
            auto const count{cases.size()};
            for (std::size_t i{}; i < count; ++i) {
                auto const target{cases[i]};
                auto const name{case_path(prefix, values[i])};
                selection.push_back(i);

                auto const expand{target && composite(target->kind()) && !typed(*target, true)};
                if (expand) {
                    factories(*target, name + "_", selection);
                }
                if (!expand || target->kind() != K::TaggedUnion) {
                    constructor("make_" + name, selection);
                }

                selection.pop_back();
            }
            emitted = true;
        }
        return emitted;
    }

    void constructor(std::string const& factory, std::span<std::size_t const> selection) {
        std::vector<FunctionParameterId> params;
        std::vector<Expr> encoded;
        Nodes body;
        bool check_result{};
        auto input = [&](TypeId logical, std::string const& name, bool payload) {
            auto const object{typed(logical, payload)};
            auto const raw{!object && logical.kind() == K::TaggedUnion};
            auto const param{scalar_owner() ? "value" : name + (raw ? "_encoded" : "_value")};
            params.push_back(const_parameter(
                scalar_owner() ? type("value_type") : value_type(logical, payload), param));
            auto const argument{named(param)};
            if (raw) {
                check_result = true;
                body.push_back(
                    assertion(binary(BinaryOperator::LessEqual,
                                     argument,
                                     member_access(named(name + "_layout"), "value_mask"))));
            }
            auto const source{raw ? argument : encode_input(body, logical, name, argument, object)};
            encoded.push_back(pack(name + "_layout", source));
        };

        auto collect = [&](auto&& self,
                           TypeId logical,
                           std::string const& prefix,
                           std::span<std::size_t const> route) -> void {
            if (logical.kind() == K::Record) {
                auto const members{graph_.records().members(logical)};
                auto const count{members.size()};
                for (std::size_t i{}; i < count; ++i) {
                    auto const member{members[i]};
                    auto const target{graph_.records().member_type[member]};
                    auto const name{path(prefix, member)};
                    if (!route.empty() && i == route.front()) {
                        self(self, target, name + "_", route.subspan(1));
                    } else if (target.kind() == K::Record && !typed(target, false)) {
                        self(self, target, name + "_", {});
                    } else {
                        input(target, name, false);
                    }
                }
            } else if (logical.kind() == K::TaggedUnion) {
                auto const tag{graph_.tagged_unions().tags[logical.tagged_union().value()]};
                auto const index{route.front()};
                auto const value{graph_.enums().values(tag)[index]};
                encoded.push_back(pack(prefix + "kind_layout", tag_code(tag, value)));
                auto const target{graph_.tagged_unions().cases(logical)[index]};
                if (!target) {
                    return;
                }

                auto const name{case_path(prefix, value)};
                if (route.size() > 1 || (target->kind() == K::Record && !typed(*target, true))) {
                    self(self, *target, name + "_", route.subspan(1));
                } else {
                    input(*target, name, true);
                }
            } else {
                input(logical, "value", false);
            }
        };
        collect(collect, type_, "", selection);
        auto bits{encoded.front()};
        for (auto part : std::span{encoded}.subspan(1)) {
            bits = binary(BinaryOperator::BitwiseOr, bits, part);
        }
        if (encoded.size() > 1) {
            bits = cast("storage_type", bits);
        }

        auto const validate_result{check_result || record_invalid(type_)};
        if (!factory.empty()) {
            auto const value{invoke("from_raw", {bits})};
            if (validate_result) {
                body.push_back(variable("auto", "result", value));
                body.push_back(assertion(member_call(named("result"), "is_valid")));
                body.push_back(return_stmt(named("result")));
            } else {
                body.push_back(return_stmt(value));
            }

            functions_.push_back(
                emit_function(factory, name_, FunctionReceiver::static_, params, body));
        } else {
            if (validate_result) {
                body.push_back(assertion(invoke("is_valid")));
            }

            std::array const initializers{MemberInitializer{text("Base"), bits}};
            constructors_.push_back(
                add_function({.name = name(name_),
                              .kind = FunctionKind::explicit_constructor,
                              .parameters = params,
                              .implementation = {.kind = FunctionImplementationKind::body,
                                                 .body = body,
                                                 .initializers = initializers},
                              .exception_kind = FunctionExceptionKind::noexcept_,
                              .flags = FunctionDefinition::constexpr_function}));
        }
    }

    LoweringContext& context_;
    TypeGraph const& graph_;
    TypeId type_;
    std::string name_;
    Nodes metadata_;
    Nodes constructors_;
    Nodes operators_;
    Nodes functions_;
};

} // namespace

auto lower_packed_value(LoweringContext& ctx, TypeId type) -> ErrorOr<DeclarationEmission> {
    using Result = ErrorOr<DeclarationEmission>;
    auto nodes{PackedEmitter{ctx, type}.emit()};
    RETURN_IF_ERROR(nodes);
    return DeclarationEmission{.header = std::move(*nodes)};
}

} // namespace lispb::cpp::detail
