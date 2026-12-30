#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include <ioj/frame_array.h>

#include <lispb/constants.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/cpp/syntax.h>
#include <lispb/declaration_names.h>
#include <lispb/enums.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/records.h>
#include <lispb/signed_magnitude.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cstdint>
#include <optional>
#include <utility>

namespace lispb::cpp::detail {
namespace {

class RecordLowering : public CppIRBuilder {
  public:
    explicit RecordLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto record_node(LoweringContext& ctx, Constants const& constants, TypeId record_id) -> NodeId {
        auto const& standard{ctx.ir.types.standard_types()};
        auto const& records{ctx.graph.records()};
        auto const row{record_id.record().value()};
        auto const name{pascal_case(ctx.text(ctx.graph.name(record_id)))};
        NodeListBuilder members;

        if (records.generate_member_names[row]) {
            ioj::FrameArray<Syntax> names;

            for (auto const field : records.members(record_id)) {
                names.push_back(string_literal(snake_case(ctx.text(records.member_name[field]))));
            }

            auto const array_type{template_type(
                standard.array,
                {type_reference(standard.string_view), literal(static_cast<int>(names.size()))})};
            members.add(constexpr_member(array_type, "member_names", init_list(names.view())));
        }

        if (records.comparison[row] != lispb::LanguageKeyword::None) {
            auto const three_way{records.comparison[row] == lispb::LanguageKeyword::ThreeWay};
            FunctionDefinition const comparison{
                .name = this->name(three_way ? "operator<=>" : "operator=="),
                .return_type = three_way ? intern_type("auto", {"compare"}) : standard.bool_,
                .parameters = {parameter(name + " const&", "")},
                .implementation = {.kind = FunctionImplementationKind::defaulted},
                .receiver = FunctionReceiver::const_};
            members.add(add_function(comparison));
        }

        Exprs exprs;
        for (auto member : records.members(record_id)) {
            auto const type{ctx.resolve(records.member_type[member])};
            std::optional<Syntax> default_syntax{};

            switch (records.member_default_policy[member]) {
                case MemberDefault::Inherited:
                    default_syntax = init_list({});
                    break;
                case MemberDefault::Explicit: {
                    auto const value{constants.materialize(records.member_default[member], exprs)};
                    default_syntax = member_value(ctx, exprs, value);
                    break;
                }
                case MemberDefault::Uninitialised:
                    break;
            }

            members.add(instance_member(
                type, snake_case(ctx.text(records.member_name[member])), default_syntax));
        }

        members.append(lower_posts(ctx, record_id));

        return add_record({.name = this->name(name), .children = members.build()});
    }

  private:
    // External mappings must support the same default and list initialization forms.
    auto member_value(LoweringContext& ctx, Exprs const& exprs, ExprId value) -> Syntax {
        if (value.kind() != lispb::ExprKind::Record) {
            return scalar_value(ctx, exprs, value);
        }

        auto const type{exprs.type(value)};
        auto const arguments{exprs.record_arguments(value)};
        auto const count{arguments.size()};
        auto const& records{ctx.graph.records()};
        auto const row{type.record().value()};
        auto const subset{records.constructor_subset[row]};
        // Selected members are strictly increasing, so the last index identifies a prefix.
        auto const designated{count != 0 && count == subset.size() &&
                              subset.back() + 1 != records.member_ranges[row].start() + count};

        ioj::FrameArray<Syntax> elements;
        elements.reserve(static_cast<std::uint32_t>(count));
        for (std::uint32_t i{}; i < count; ++i) {
            auto const argument{arguments[i]};
            auto const field_type{exprs.type(argument)};
            auto element{scalar_value(ctx, exprs, argument)};
            if (field_type.kind() == TypeKind::IntegerScalar ||
                field_type.kind() == TypeKind::FloatingPointScalar) {
                // Aggregate elements use copy initialization, which excludes explicit constructors.
                element = init_list({element}, ctx.resolve(field_type));
            }

            if (designated) {
                auto const field{snake_case(ctx.text(records.member_name[subset[i]]))};
                elements.push_back(ctx.ir.designated_initializer(store_text(field), element));
            } else {
                elements.push_back(element);
            }
        }

        return init_list(elements.view());
    }

    auto scalar_value(LoweringContext& ctx, Exprs const& exprs, ExprId value) -> Expr {
        auto const type{exprs.type(value)};
        switch (value.kind()) {
            case lispb::ExprKind::IntegerLiteral:
                return integer_literal(ctx.graph, type, exprs.integer(value));
            case lispb::ExprKind::Float32Literal:
                return literal(exprs.float32(value));
            case lispb::ExprKind::Float64Literal:
                return literal(exprs.float64(value));
            case lispb::ExprKind::BooleanLiteral:
                return literal(exprs.boolean(value));
            case lispb::ExprKind::Enumeration: {
                auto const name{ctx.graph.enums().enumerator_name[exprs.enumerator(value)]};
                return scope_member(ctx.resolve(type), pascal_case(ctx.text(name)));
            }
            default:
                std::unreachable();
        }
    }

    auto integer_literal(TypeGraph const& graph, TypeId type, SignedMagnitude value) -> Expr {
        auto const bits{storage_bits(graph.bit_width(type))};
        if (graph.is_signed_integer(type)) {
            auto const number{packed_integer_as_signed(value)};
            switch (bits) {
                case 8:
                    return literal(static_cast<std::int8_t>(number));
                case 16:
                    return literal(static_cast<std::int16_t>(number));
                case 32:
                    return literal(static_cast<std::int32_t>(number));
                case 64:
                    return literal(number);
            }
        }

        switch (bits) {
            case 8:
                return literal(static_cast<std::uint8_t>(value.magnitude));
            case 16:
                return literal(static_cast<std::uint16_t>(value.magnitude));
            case 32:
                return literal(static_cast<std::uint32_t>(value.magnitude));
            case 64:
                return literal(value.magnitude);
        }

        std::unreachable();
    }
};

} // namespace

auto lower_record(LoweringContext& ctx, Constants const& constants, TypeId schema)
    -> DeclarationEmission {
    return {.header = {RecordLowering{ctx.ir}.record_node(ctx, constants, schema)}};
}

} // namespace lispb::cpp::detail
