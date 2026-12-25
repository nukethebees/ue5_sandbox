#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/member_initializers.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/cpp/variable_flags.h>
#include <lispb/declaration_names.h>
#include <lispb/language_keyword.h>
#include <lispb/soas.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

struct PhysicalColumn {
    std::string field;
    CppTypeId type;
};

class SoaLowering : public CppIRBuilder {
  public:
    explicit SoaLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, TypeId schema) -> DeclarationEmission {
        auto const owner{pascal_case(ctx.text(ctx.graph.name(schema)))};
        auto const& soas{ctx.graph.soas()};
        std::vector<PhysicalColumn> columns;
        NodeListBuilder projections;
        NodeListBuilder accessors;
        for (auto const member : soas.members(schema)) {
            auto const column{snake_case(ctx.text(soas.column_name[member]))};
            auto const type{soas.column_type[member]};
            auto const first{columns.size()};
            auto const resolved{ctx.resolve(type)};
            if (type.kind() == TypeKind::Table) {
                flatten(ctx, type, column + "_", columns);
                projections.add(nested_view(column, resolved, std::span{columns}.subspan(first)));
            } else {
                columns.push_back({column + "_", resolved});
                projections.add(span_accessor(column, columns.back()));
            }

            accessors.add(owner_accessor(column));
        }

        NodeListBuilder members;
        members.add(view(projections, columns));
        members.add(constructor(owner));
        members.add(special_members(ctx.ir, owner));
        for (auto const field : {"size", "capacity", "max_size"}) {
            members.add(row_count(field));
        }

        members.add(reserve());
        members.add(insertions(ctx.ir));
        members.add(remove_at_swap());
        members.add(
            operation("reset",
                      std_types().void_,
                      {},
                      {expr_stmt(binary(BinaryOperator::Assign, named("size_"), literal(0)))}));
        members.add(capture_view());
        members.add(owner_accessor("slice"));
        members.append(accessors.build());
        members.add(access(LanguageKeyword::Private));
        members.add(take_storage());
        members.add(column_padding(ctx.ir));
        members.add(column_extent());
        members.add(initialise_storage());
        members.add(append_rows());

        members.add(
            instance_member(intern_type("std::byte*"), store_text("base_"), named("nullptr")));
        members.add(instance_member(std_types().u32, store_text("size_"), literal(0u)));
        members.add(instance_member(std_types().u32, store_text("capacity_"), literal(0u)));
        members.add(instance_member(std_types().u32, store_text("max_size_")));
        members.add(instance_member(std_types().u32, store_text("growth_rows_")));
        for (auto const& column : columns) {
            members.add(instance_member(
                decorate_type(column.type, "", "*"), store_text(column.field), named("nullptr")));
        }

        return {.header = {add_record({
                    .name = name(owner),
                    .children = members.build(),
                    .dependencies = {store_text("ioj/memory/virtual_region.h"),
                                     store_text("ioj/require.h"),
                                     store_text("algorithm"),
                                     store_text("cassert"),
                                     store_text("cstddef"),
                                     store_text("limits"),
                                     store_text("memory"),
                                     store_text("utility")},
                })}};
    }

  private:
    void flatten(LoweringContext& ctx,
                 TypeId schema,
                 std::string const& prefix,
                 std::vector<PhysicalColumn>& columns) {
        auto const& soas{ctx.graph.soas()};
        for (auto const member : soas.members(schema)) {
            auto const path{prefix + snake_case(ctx.text(soas.column_name[member])) + "_"};
            auto const type{soas.column_type[member]};
            if (type.kind() == TypeKind::Table) {
                flatten(ctx, type, path, columns);
            } else {
                columns.push_back({path, ctx.resolve(type)});
            }
        }
    }

    auto raw(std::string_view body) -> NodeId { return raw_lines(std::array{store_text(body)}); }

    auto operation(std::string_view function,
                   CppTypeId result,
                   std::vector<FunctionParameterId> parameters,
                   Nodes body,
                   FunctionReceiver receiver = FunctionReceiver::unqualified,
                   TemplateId declaration = {}) -> NodeId {
        return add_function({.name = name(function),
                             .return_type = result,
                             .parameters = std::move(parameters),
                             .implementation = {.body = std::move(body)},
                             .exception_kind = FunctionExceptionKind::noexcept_,
                             .receiver = receiver,
                             .template_declaration = declaration});
    }

    auto row_count(std::string const& field) -> NodeId {
        return operation(field,
                         std_types().u32,
                         {},
                         {return_stmt(named(field + "_"))},
                         FunctionReceiver::const_);
    }

    auto element_type(CppTypeId type) -> CppTypeId {
        return template_type(intern_type("std::conditional_t", {store_text("type_traits")}),
                             {intern_type("ReadOnly"), decorate_type(type, "", " const"), type});
    }

    auto span_accessor(std::string const& column, PhysicalColumn const& leaf) -> NodeId {
        auto const span{template_type(intern_type("std::span", {store_text("span")}),
                                      {element_type(leaf.type)})};
        return operation(column,
                         span,
                         {},
                         {return_stmt(init_list({named(leaf.field), named("size_")}))},
                         FunctionReceiver::const_);
    }

    auto nested_view(std::string const& column,
                     CppTypeId table,
                     std::span<PhysicalColumn const> leaves) -> NodeId {
        auto const result{template_type(nested_type(table, "View"), {intern_type("ReadOnly")})};
        std::vector<Syntax> arguments{named("size_")};
        for (auto const& leaf : leaves) {
            arguments.push_back(named(leaf.field));
        }

        return operation(
            column, result, {}, {return_stmt(init_list(arguments))}, FunctionReceiver::const_);
    }

    auto view(NodeListBuilder& projections, std::span<PhysicalColumn const> columns) -> NodeId {
        NodeListBuilder members;
        members.add(row_count("size"));
        members.add(
            operation("slice",
                      intern_type("View"),
                      {parameter(std_types().u32, "first"), parameter(std_types().u32, "count")},
                      {raw(R"(assert(first <= size_ && count <= size_ - first);
auto const& [rows, ...columns]{*this};
return {count, (columns + first)...};)")},
                      FunctionReceiver::const_));
        members.append(projections.build());
        members.add(instance_member(std_types().u32, store_text("size_")));
        for (auto const& column : columns) {
            members.add(instance_member(decorate_type(element_type(column.type), "", "*"),
                                        store_text(column.field)));
        }

        return add_record({.name = name("View"),
                           .children = members.build(),
                           .template_declaration = template_declaration({value_template_parameter(
                               std_types().bool_, store_text("ReadOnly"))})});
    }

    auto capture_view() -> NodeId {
        return operation(
            "view",
            intern_type("auto"),
            {parameter("this auto&", "self")},
            {raw(R"(auto const& [base, rows, committed, limit, growth, ...columns]{self};
return View<std::is_const_v<std::remove_reference_t<decltype(self)>>>{rows, columns...};)")});
    }

    auto owner_accessor(std::string_view column) -> NodeId {
        std::vector<FunctionParameterId> parameters{parameter("this auto&", "self")};
        std::vector<Syntax> arguments;
        if (column == "slice") {
            parameters.push_back(parameter(std_types().u32, "first"));
            parameters.push_back(parameter(std_types().u32, "count"));
            arguments = {named("first"), named("count")};
        }

        auto const captured{member_call(named("self"), "view")};
        return operation(column,
                         intern_type("auto"),
                         std::move(parameters),
                         {return_stmt(member_call(captured, column, arguments))});
    }

    auto constructor(std::string const& owner) -> NodeId {
        std::array const initializers{
            MemberInitializer{store_text("max_size_"), named("max_size")},
            MemberInitializer{store_text("growth_rows_"), named("growth_rows")}};
        return add_function(
            {.name = name(owner),
             .kind = FunctionKind::constructor,
             .parameters = {parameter(std_types().u32, "max_size"),
                            parameter(std_types().u32, "growth_rows")},
             .implementation = {.body = {expr_stmt(call(name("initialise_storage")))},
                                .initializers = initializers},
             .exception_kind = FunctionExceptionKind::noexcept_});
    }

    auto special_members(CppIR& ir, std::string const& owner) -> NodeId {
        auto const node{raw(std::format(R"(~{0}() noexcept {{ ioj::memory::release_bytes(base_); }}

{0}({0} const&) = delete;
auto operator=({0} const&) -> {0}& = delete;

{0}({0}&& other) noexcept {{ take_storage(other); }}
auto operator=({0}&& other) noexcept -> {0}& {{
    if (this != &other) {{
        ioj::memory::release_bytes(base_);
        take_storage(other);
    }}

    return *this;
}})",
                                        owner))};
        ir.set_scope_bindings(node, {});
        return node;
    }

    auto take_storage() -> NodeId {
        return operation("take_storage",
                         std_types().void_,
                         {parameter("auto&", "other")},
                         {raw(R"(auto& [...destination]{*this};
auto& [...source]{other};
((destination = std::exchange(source, {})), ...);)")});
    }

    auto column_padding(CppIR& ir) -> NodeId {
        auto const element{named_type("T", NameOrigin::enclosing)};
        auto const trait = [&](std::string_view symbol) -> Expr {
            auto const primary{named_type(symbol, NameOrigin::global, {store_text("type_traits")})};
            return ir.dependent_reference(
                template_id(type_reference(primary), {type_reference(element)}));
        };
        auto const trivial{binary(BinaryOperator::LogicalAnd,
                                  trait("std::is_trivially_copyable_v"),
                                  trait("std::is_trivially_destructible_v"))};
        auto const assignable{binary(BinaryOperator::LogicalAnd,
                                     trait("std::is_default_constructible_v"),
                                     trait("std::is_copy_assignable_v"))};

        constexpr VariableOptions local{.flags = VariableFlags{false, true}};
        auto const memory{named_type(
            "ioj::memory", NameOrigin::global, {store_text("ioj/memory/virtual_region.h")})};
        auto const maximum{named_type("std::max", NameOrigin::global, {store_text("algorithm")})};
        auto const stride{template_call(type_reference(maximum),
                                        {type_reference(std_types().size_t)},
                                        {literal(64), align_of(element)})};
        auto const remainder{binary(BinaryOperator::Modulo, named("unit"), named("stride"))};
        auto const slots{binary(BinaryOperator::Divide, named("unit"), named("stride"))};
        auto const slot{binary(BinaryOperator::Modulo, named("ordinal"), slots)};

        return operation("column_padding",
                         std_types().size_t,
                         {parameter(std_types().size_t, "ordinal")},
                         {static_assertion(trivial),
                          static_assertion(assignable),
                          variable(intern_type("auto"),
                                   name("unit"),
                                   scope_member(memory, "commitment_granularity"),
                                   local),
                          variable(intern_type("auto"), name("stride"), stride, local),
                          static_assertion(binary(BinaryOperator::Equal, remainder, literal(0))),
                          return_stmt(binary(BinaryOperator::Multiply, slot, named("stride")))},
                         FunctionReceiver::static_,
                         template_declaration({type_template_parameter(store_text("T"))}));
    }

    auto column_extent() -> NodeId {
        constexpr VariableOptions local{.flags = VariableFlags{false, true}};
        auto const memory{named_type(
            "ioj::memory", NameOrigin::global, {store_text("ioj/memory/virtual_region.h")})};
        auto const limits{template_type(
            named_type("std::numeric_limits", NameOrigin::global, {store_text("limits")}),
            {std_types().size_t})};
        auto const require{
            named_type("ioj::require", NameOrigin::global, {store_text("ioj/require.h")})};
        auto const stride{size_of(named_type("T", NameOrigin::enclosing))};
        auto const available{binary(BinaryOperator::Subtract, named("limit"), named("padding"))};
        auto const fits{binary(BinaryOperator::LessEqual,
                               named("rows"),
                               binary(BinaryOperator::Divide, available, stride))};
        auto const bytes{binary(BinaryOperator::Add,
                                named("padding"),
                                binary(BinaryOperator::Multiply, named("rows"), stride))};

        auto const adjustment{binary(BinaryOperator::Subtract, named("unit"), literal(1))};
        auto const can_round{binary(BinaryOperator::LessEqual,
                                    named("bytes"),
                                    binary(BinaryOperator::Subtract, named("limit"), adjustment))};
        auto const units{binary(BinaryOperator::Divide,
                                binary(BinaryOperator::Add, named("bytes"), adjustment),
                                named("unit"))};

        return operation(
            "column_extent",
            std_types().size_t,
            {parameter(std_types().size_t, "padding"), parameter(std_types().size_t, "rows")},
            {variable(intern_type("auto"),
                      name("unit"),
                      scope_member(memory, "commitment_granularity"),
                      local),
             variable(intern_type("auto"), name("limit"), call(scope_name(limits, "max")), local),
             expr_stmt(call(require, {fits, string_literal("Table column size overflow")})),
             variable("auto const", "bytes", bytes),
             expr_stmt(
                 call(require, {can_round, string_literal("Table column rounding overflow")})),
             return_stmt(binary(BinaryOperator::Multiply, units, named("unit")))},
            FunctionReceiver::static_,
            template_declaration({type_template_parameter(store_text("T"))}));
    }

    auto initialise_storage() -> NodeId {
        return operation("initialise_storage",
                         std_types().void_,
                         {parameter("this auto&", "self")},
                         {raw(R"(auto& [base, rows, committed, limit, growth, ...columns]{self};
if (limit == 0) {
    return;
}

std::size_t ordinal{};
std::size_t total{};
template for (auto* column : {columns...}) {
    using T = std::remove_pointer_t<decltype(column)>;
    auto const padding{column_padding<T>(ordinal++)};
    auto const bytes{column_extent<T>(padding, limit)};
    ioj::require(bytes <= std::numeric_limits<std::size_t>::max() - total, "Table reservation overflow");
    total += bytes;
}

base = ioj::memory::reserve_bytes(total);

ordinal = 0;
auto* start{base};
template for (auto& column : {columns...}) {
    using T = std::remove_reference_t<decltype(*column)>;
    auto const padding{column_padding<T>(ordinal++)};
    column = reinterpret_cast<T*>(start + padding);
    start += column_extent<T>(padding, limit);
})")});
    }

    auto reserve() -> NodeId {
        return operation("reserve",
                         std_types().void_,
                         {parameter("this auto&", "self"), parameter(std_types().u32, "required")},
                         {raw(R"(auto& [base, rows, committed, limit, growth, ...columns]{self};
if (required <= committed) {
    return;
}

ioj::require(required <= limit, "Table reservation exceeded");
auto const target{std::max(required, committed + std::min(growth, limit - committed))};
std::size_t usable{limit};
std::size_t ordinal{};
template for (auto* column : {columns...}) {
    using T = std::remove_pointer_t<decltype(column)>;
    auto const padding{column_padding<T>(ordinal++)};
    auto const previous{committed == 0 ? 0 : column_extent<T>(padding, committed)};
    auto const next{column_extent<T>(padding, target)};
    if (next > previous) {
        auto* const start{reinterpret_cast<std::byte*>(column) - padding + previous};
        ioj::memory::commit_bytes(start, next - previous);
    }

    usable = std::min(usable, (next - padding) / sizeof(T));
}

committed = static_cast<std::uint32_t>(usable);)")});
    }

    auto insertions(CppIR& ir) -> NodeId {
        auto const node{
            raw(R"(View<false> unchecked_add_uninitialised(std::uint32_t count = 1) noexcept {
    return append_rows<false>(count);
}

View<false> unchecked_add_defaulted(std::uint32_t count = 1) noexcept {
    return append_rows<true>(count);
})")};
        ir.set_scope_bindings(node,
                              std::array{store_text("unchecked_add_uninitialised"),
                                         store_text("unchecked_add_defaulted")});
        return node;
    }

    auto append_rows() -> NodeId {
        return operation("append_rows",
                         intern_type("View<false>"),
                         {parameter(std_types().u32, "count")},
                         {raw(R"(assert(count <= capacity_ - size_);
auto const first{size_};
auto& [base, rows, committed, limit, growth, ...columns]{*this};
if (count != 0) {
    template for (auto* column : {columns...}) {
        if constexpr (Defaulted) {
            std::uninitialized_value_construct_n(column + first, count);
        } else {
            std::uninitialized_default_construct_n(column + first, count);
        }
    }

    rows += count;
}

return {count, (columns + first)...};)")},
                         FunctionReceiver::unqualified,
                         template_declaration({value_template_parameter(std_types().bool_,
                                                                        store_text("Defaulted"))}));
    }

    auto remove_at_swap() -> NodeId {
        return operation("unchecked_remove_at_swap",
                         std_types().void_,
                         {parameter("this auto&", "self"), parameter(std_types().u32, "index")},
                         {raw(R"(auto& [base, rows, committed, limit, growth, ...columns]{self};
assert(index < rows);
auto const last{--rows};
if (index != last) {
    ((columns[index] = columns[last]), ...);
})")});
    }
};

} // namespace

auto lower_soa_declaration(LoweringContext& ctx, TypeId schema) -> DeclarationEmission {
    return SoaLowering{ctx.ir}.lower(ctx, schema);
}

} // namespace lispb::cpp::detail
