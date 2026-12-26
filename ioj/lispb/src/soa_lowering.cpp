#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_implementation_kind.h>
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
        members.add(view(ctx, schema, projections, columns));
        members.add(blank_line());
        members.add(constructor(owner));
        members.add(blank_line());
        members.append(special_members(ctx.ir, owner));
        members.add(blank_line());
        for (auto const field : {"size", "capacity", "max_size"}) {
            members.add(row_count(field));
        }

        members.add(blank_line());
        members.add(reserve());
        members.add(blank_line());
        members.add(insertions(ctx.ir));
        members.add(blank_line());
        members.add(line_comment("For both append operations, source rows must remain valid and"));
        members.add(line_comment("disjoint from the appended ranges. Growth preserves addresses,"));
        members.add(line_comment("so disjoint slices of this owner are valid sources."));
        members.add(append(true));
        members.add(blank_line());
        members.add(append(false));
        members.add(blank_line());
        members.add(remove_at_swap());
        members.add(blank_line());
        members.add(
            operation("reset",
                      std_types().void_,
                      {},
                      {expr_stmt(binary(BinaryOperator::Assign, named("size_"), literal(0)))}));
        members.add(blank_line());
        members.add(capture_view());
        members.add(blank_line());
        members.add(owner_accessor("slice"));
        members.add(blank_line());
        members.append(accessors.build());
        members.add(blank_line());
        members.add(access(LanguageKeyword::Private));
        members.add(take_storage());
        members.add(blank_line());
        members.add(column_padding(ctx.ir));
        members.add(blank_line());
        members.add(column_extent());
        members.add(blank_line());
        members.add(initialise_storage());
        members.add(blank_line());
        members.add(unchecked_grow());
        members.add(blank_line());
        members.add(append_rows());
        members.add(blank_line());
        members.add(append_view(ctx.ir));

        members.add(blank_line());
        auto const byte{named_type("std::byte", NameOrigin::global, {store_text("cstddef")})};
        members.add(
            instance_member(decorate_type(byte, "", "*"), store_text("base_"), named("nullptr")));
        members.add(instance_member(std_types().u32, store_text("size_"), literal(0u)));
        members.add(instance_member(std_types().u32, store_text("capacity_"), literal(0u)));
        members.add(instance_member(std_types().u32, store_text("max_size_")));
        for (auto const& column : columns) {
            members.add(instance_member(
                decorate_type(column.type, "", "*"), store_text(column.field), named("nullptr")));
        }

        return {.header = {add_record({
                    .name = name(owner),
                    .children = members.build(),
                    .dependencies = {store_text("memory"), store_text("utility")},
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
                   TemplateId declaration = {},
                   FunctionFlags flags = {}) -> NodeId {
        auto const kind{result == std_types().void_ || result == intern_type("auto")
                            ? FunctionKind::ordinary
                            : FunctionKind::trailing_return};
        return add_function({.name = name(function),
                             .return_type = result,
                             .kind = kind,
                             .parameters = std::move(parameters),
                             .implementation = {.body = std::move(body)},
                             .exception_kind = FunctionExceptionKind::noexcept_,
                             .receiver = receiver,
                             .flags = flags,
                             .template_declaration = declaration});
    }

    auto row_count(std::string const& field) -> NodeId {
        return operation(field,
                         std_types().u32,
                         {},
                         {return_stmt(named(field + "_"))},
                         FunctionReceiver::const_);
    }

    auto column_alias() -> NodeId {
        auto const type{intern_type("T")};
        auto const element{
            template_type(intern_type("std::conditional_t", {store_text("type_traits")}),
                          {named("ReadOnly"),
                           type_reference(decorate_type(type, "", " const")),
                           type_reference(type)})};
        return using_declaration(store_text("Col"),
                                 element,
                                 template_declaration({type_template_parameter(store_text("T"))}));
    }

    auto element_type(CppTypeId type) -> CppTypeId {
        return template_type(intern_type("Col"), {type});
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
        auto const result{template_type(nested_type(table, "View"), {named("ReadOnly")})};
        std::vector<Syntax> arguments{named("size_")};
        for (auto const& leaf : leaves) {
            arguments.push_back(named(leaf.field));
        }

        return operation(
            column, result, {}, {return_stmt(init_list(arguments))}, FunctionReceiver::const_);
    }

    static auto writable(Soas const& soas, TypeId schema) -> bool {
        if (!soas.equivalent_type[schema.table().value()]) {
            return false;
        }

        for (auto const member : soas.members(schema)) {
            auto const type{soas.column_type[member]};
            if (!soas.column_equivalent_member[member].value ||
                (type.kind() == TypeKind::Table && !writable(soas, type))) {
                return false;
            }
        }

        return true;
    }

    void equivalent_operations(LoweringContext& ctx, TypeId schema, NodeListBuilder& members) {
        auto const& soas{ctx.graph.soas()};
        auto const equivalent{soas.equivalent_type[schema.table().value()]};
        if (!equivalent) {
            return;
        }

        auto const result{ctx.resolve(*equivalent)};
        auto const can_set{writable(soas, schema)};
        auto const index{named("index")};
        auto const bounds{assertion(binary(BinaryOperator::Less, index, named("size_")))};
        std::vector<Syntax> values;
        Nodes assignments{bounds};
        for (auto const member : soas.members(schema)) {
            auto const column{snake_case(ctx.text(soas.column_name[member]))};
            auto const nested{soas.column_type[member].kind() == TypeKind::Table};
            auto const source{nested ? call(name(column)) : named(column + "_")};
            auto const element{subscript(source, index)};
            values.push_back(element);

            if (!can_set) {
                continue;
            }

            auto const mapping{snake_case(ctx.text(soas.column_equivalent_member[member]))};
            auto const value{soas.column_equivalent_accessor[member]
                                 ? member_call(named("value"), mapping)
                                 : member_access(named("value"), mapping)};
            assignments.push_back(expr_stmt(nested
                                                ? member_call(source, "set", {index, value})
                                                : binary(BinaryOperator::Assign, element, value)));
        }

        members.add(operation("operator[]",
                              result,
                              {parameter(std_types().u32, "index")},
                              {bounds, return_stmt(init_list(values, result))},
                              FunctionReceiver::const_));
        members.add(blank_line());
        if (can_set) {
            auto const constrained{decorate_type(std_types().void_, "", " requires (!ReadOnly)")};
            members.add(operation("set",
                                  constrained,
                                  {parameter(std_types().u32, "index"), parameter(result, "value")},
                                  std::move(assignments),
                                  FunctionReceiver::const_));
            members.add(blank_line());
        }
    }

    auto view(LoweringContext& ctx,
              TypeId schema,
              NodeListBuilder& projections,
              std::span<PhysicalColumn const> columns) -> NodeId {
        NodeListBuilder members;
        members.add(column_alias());
        members.add(blank_line());
        equivalent_operations(ctx, schema, members);
        members.add(row_count("size"));
        members.add(blank_line());
        auto const remaining{binary(BinaryOperator::Subtract, named("size_"), named("first"))};
        auto const in_bounds{
            binary(BinaryOperator::LogicalAnd,
                   binary(BinaryOperator::LessEqual, named("first"), named("size_")),
                   binary(BinaryOperator::LessEqual, named("count"), remaining))};
        members.add(
            operation("slice",
                      intern_type("View"),
                      {parameter(std_types().u32, "first"), parameter(std_types().u32, "count")},
                      {assertion(in_bounds), raw(R"(auto const& [rows, ...columns]{*this};
return {count, (columns + first)...};)")},
                      FunctionReceiver::const_));
        members.add(blank_line());
        members.append(projections.build());
        members.add(blank_line());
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
        return operation("view",
                         intern_type("auto"),
                         {parameter("this auto&", "self")},
                         {raw(R"(auto const& [base, rows, committed, limit, ...columns]{self};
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
            MemberInitializer{store_text("max_size_"), named("max_size")}};
        return add_function(
            {.name = name(owner),
             .kind = FunctionKind::explicit_constructor,
             .parameters = {parameter(std_types().u32, "max_size")},
             .implementation = {.body = {expr_stmt(call(name("initialise_storage")))},
                                .initializers = initializers},
             .exception_kind = FunctionExceptionKind::noexcept_});
    }

    auto special_members(CppIR& ir, std::string const& owner) -> Nodes {
        auto const destructor{
            raw("~" + owner + "() noexcept { ioj::memory::release_bytes(base_); }")};
        ir.set_scope_bindings(destructor, {});

        auto const type{named_type(owner, NameOrigin::enclosing)};
        auto const reference{decorate_type(type, "", "&")};
        auto const copy_source{decorate_type(type, "", " const&")};
        auto const move_source{decorate_type(type, "", "&&")};
        auto const release{named_type("ioj::memory::release_bytes",
                                      NameOrigin::global,
                                      {store_text("ioj/memory/virtual_region.h")})};
        auto const distinct{binary(BinaryOperator::NotEqual,
                                   named("this"),
                                   unary(UnaryOperator::AddressOf, named("other")))};
        auto const transfer{call(name("take_storage"), {named("other")})};

        return {
            destructor,
            blank_line(),
            add_function({.name = name(owner),
                          .kind = FunctionKind::constructor,
                          .parameters = {parameter(copy_source)},
                          .implementation = {.kind = FunctionImplementationKind::deleted}}),
            add_function({.name = name("operator="),
                          .return_type = reference,
                          .kind = FunctionKind::trailing_return,
                          .parameters = {parameter(copy_source)},
                          .implementation = {.kind = FunctionImplementationKind::deleted}}),
            blank_line(),
            add_function({.name = name(owner),
                          .kind = FunctionKind::constructor,
                          .parameters = {parameter(move_source, "other")},
                          .implementation = {.body = {expr_stmt(transfer)}},
                          .exception_kind = FunctionExceptionKind::noexcept_}),
            blank_line(),
            operation("operator=",
                      reference,
                      {parameter(move_source, "other")},
                      {if_stmt(distinct,
                               save_nodes({expr_stmt(call(release, {named("base_")})),
                                           expr_stmt(transfer)})),
                       blank_line(),
                       return_stmt(unary(UnaryOperator::Dereference, named("this")))}),
        };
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
                          blank_line(),
                          variable(intern_type("auto"),
                                   name("unit"),
                                   scope_member(memory, "commitment_granularity"),
                                   local),
                          variable(intern_type("auto"), name("stride"), stride, local),
                          static_assertion(binary(BinaryOperator::Equal, remainder, literal(0))),
                          blank_line(),
                          return_stmt(binary(BinaryOperator::Multiply, slot, named("stride")))},
                         FunctionReceiver::static_,
                         template_declaration({type_template_parameter(store_text("T"))}),
                         FunctionDefinition::constexpr_function);
    }

    auto numeric_max(CppTypeId type) -> Expr {
        auto const limits{template_type(
            named_type("std::numeric_limits", NameOrigin::global, {store_text("limits")}), {type})};
        return call(scope_name(limits, "max"));
    }

    auto column_extent() -> NodeId {
        constexpr VariableOptions local{.flags = VariableFlags{false, true}};
        auto const memory{named_type(
            "ioj::memory", NameOrigin::global, {store_text("ioj/memory/virtual_region.h")})};
        auto const stride{size_of(named_type("T", NameOrigin::enclosing))};
        auto const adjustment{binary(BinaryOperator::Subtract, named("unit"), literal(1))};
        auto const overhead{binary(BinaryOperator::Multiply, literal(2), adjustment)};
        auto const available{binary(BinaryOperator::Subtract, named("max_bytes"), overhead)};
        auto const fits{binary(BinaryOperator::LessEqual,
                               stride,
                               binary(BinaryOperator::Divide, available, named("max_rows")))};
        auto const bytes{binary(BinaryOperator::Add,
                                named("padding"),
                                binary(BinaryOperator::Multiply, named("rows"), stride))};

        auto const units{binary(BinaryOperator::Divide,
                                binary(BinaryOperator::Add, named("bytes"), adjustment),
                                named("unit"))};

        return operation(
            "column_extent",
            std_types().size_t,
            {parameter(std_types().size_t, "padding"), parameter(std_types().u32, "rows")},
            {variable(intern_type("auto"),
                      name("unit"),
                      scope_member(memory, "commitment_granularity"),
                      local),
             variable(
                 intern_type("auto"), name("max_bytes"), numeric_max(std_types().size_t), local),
             variable(intern_type("auto"), name("max_rows"), numeric_max(std_types().u32), local),
             static_assertion(fits),
             blank_line(),
             variable("auto const", "bytes", bytes),
             return_stmt(binary(BinaryOperator::Multiply, units, named("unit")))},
            FunctionReceiver::static_,
            template_declaration({type_template_parameter(store_text("T"))}),
            FunctionDefinition::constexpr_function);
    }

    auto initialise_storage() -> NodeId {
        constexpr VariableOptions local{.flags = VariableFlags{false, true}};
        auto const memory{named_type(
            "ioj::memory", NameOrigin::global, {store_text("ioj/memory/virtual_region.h")})};
        auto const max_padding{binary(
            BinaryOperator::Subtract, scope_member(memory, "commitment_granularity"), literal(1))};
        auto const reserve_bytes{named_type("ioj::memory::reserve_bytes",
                                            NameOrigin::global,
                                            {store_text("ioj/memory/virtual_region.h")})};
        return operation(
            "initialise_storage",
            std_types().void_,
            {parameter("this auto&", "self")},
            {raw("auto& [base, rows, committed, limit, ...columns]{self};"),
             if_stmt(binary(BinaryOperator::Equal, named("limit"), literal(0)),
                     save_nodes({return_stmt()})),
             blank_line(),
             variable(
                 intern_type("auto"), name("max_bytes"), numeric_max(std_types().size_t), local),
             variable(intern_type("auto"), name("max_rows"), numeric_max(std_types().u32), local),
             variable(intern_type("auto"), name("max_padding"), max_padding, local),
             raw(R"(constexpr bool reservation_fits{
    ((column_extent<std::remove_pointer_t<decltype(columns)>>(max_padding, max_rows)
        <= max_bytes / sizeof...(columns)) && ...)};)"),
             blank_line(),
             variable(std_types().size_t, "ordinal"),
             variable(std_types().size_t, "total"),
             raw(R"(template for (auto* column : {columns...}) {
    using T = std::remove_pointer_t<decltype(column)>;
    auto const padding{column_padding<T>(ordinal++)};
    auto const bytes{column_extent<T>(padding, limit)};
    if constexpr (!reservation_fits) {
        ioj::require(bytes <= max_bytes - total, "Table reservation overflow");
    }

    total += bytes;
})"),
             blank_line(),
             expr_stmt(binary(
                 BinaryOperator::Assign, named("base"), call(reserve_bytes, {named("total")}))),
             blank_line(),
             expr_stmt(binary(BinaryOperator::Assign, named("ordinal"), literal(0))),
             variable("auto*", "start", named("base")),
             raw(R"(template for (auto& column : {columns...}) {
    using T = std::remove_reference_t<decltype(*column)>;
    auto const padding{column_padding<T>(ordinal++)};
    column = reinterpret_cast<T*>(start + padding);
    start += column_extent<T>(padding, limit);
})")});
    }

    auto reserve() -> NodeId {
        auto const require{
            named_type("ioj::require", NameOrigin::global, {store_text("ioj/require.h")})};
        auto const within_limit{
            binary(BinaryOperator::LessEqual, named("required"), named("max_size_"))};

        return operation(
            "reserve",
            std_types().void_,
            {parameter(std_types().u32, "required")},
            {raw("if (required > capacity_) [[unlikely]] {"),
             expr_stmt(call(require, {within_limit, string_literal("Table reservation exceeded")})),
             expr_stmt(call(name("unchecked_grow"), {named("required")})),
             raw("}")});
    }

    auto unchecked_grow() -> NodeId {
        return operation(
            "unchecked_grow",
            std_types().void_,
            {parameter("this auto&", "self"), parameter(std_types().u32, "required")},
            {raw("auto& [base, rows, committed, limit, ...columns]{self};"),
             variable("auto const", "old_capacity", named("committed")),
             assertion(binary(BinaryOperator::Greater, named("required"), named("old_capacity"))),
             assertion(binary(BinaryOperator::LessEqual, named("required"), named("limit"))),
             blank_line(),
             variable(std_types().size_t, "usable", named("limit")),
             variable(std_types().size_t, "ordinal"),
             raw(R"(template for (auto* column : {columns...}) {
    using T = std::remove_pointer_t<decltype(column)>;
    auto const padding{column_padding<T>(ordinal++)};
    auto const previous{old_capacity == 0 ? 0 : column_extent<T>(padding, old_capacity)};
    auto const next{column_extent<T>(padding, required)};
    if (next > previous) {
        auto* const start{reinterpret_cast<std::byte*>(column) - padding + previous};
        ioj::memory::commit_bytes(start, next - previous);
    }

    usable = std::min(usable, (next - padding) / sizeof(T));
})"),
             blank_line(),
             expr_stmt(binary(BinaryOperator::Assign,
                              named("committed"),
                              static_cast_expr(std_types().u32, named("usable"))))});
    }

    auto insertions(CppIR& ir) -> NodeId {
        auto const node{raw(
            R"(auto unchecked_add_uninitialised(std::uint32_t count = 1) noexcept -> View<false> {
    return append_rows<false>(count);
}

auto unchecked_add_defaulted(std::uint32_t count = 1) noexcept -> View<false> {
    return append_rows<true>(count);
})")};
        ir.set_scope_bindings(node,
                              std::array{store_text("unchecked_add_uninitialised"),
                                         store_text("unchecked_add_defaulted")});
        return node;
    }

    auto append_rows() -> NodeId {
        auto const available{binary(BinaryOperator::Subtract, named("capacity_"), named("first"))};
        auto const guard_empty{binary(BinaryOperator::LogicalOr,
                                      named("Defaulted"),
                                      unary(UnaryOperator::LogicalNot, named("trivial")))};
        auto const empty{if_stmt(binary(BinaryOperator::Equal, named("count"), literal(0)),
                                 save_nodes({return_stmt(named("result"))}))};
        auto const construct{raw(R"(template for (auto* column : {destinations...}) {
    if constexpr (Defaulted) {
        std::uninitialized_value_construct_n(column, count);
    } else {
        std::uninitialized_default_construct_n(column, count);
    }
})")};
        auto const end{binary(BinaryOperator::Add, named("first"), named("count"))};

        return operation("append_rows",
                         template_type(intern_type("View"), {literal(false)}),
                         {parameter(std_types().u32, "count")},
                         {variable("auto const", "first", named("size_")),
                          assertion(binary(BinaryOperator::LessEqual, named("count"), available)),
                          blank_line(),
                          raw(R"(auto const& [base, rows, committed, limit, ...columns]{*this};
View<false> result{count, (columns + first)...};
auto const& [length, ...destinations]{result};)"),
                          blank_line(),
                          raw(R"(constexpr bool trivial{
    (std::is_trivially_default_constructible_v<std::remove_pointer_t<decltype(destinations)>> && ...)};)"),
                          if_stmt(guard_empty, save_nodes({empty}), true),
                          blank_line(),
                          construct,
                          blank_line(),
                          expr_stmt(binary(BinaryOperator::Assign, named("size_"), end)),
                          return_stmt(named("result"))},
                         FunctionReceiver::unqualified,
                         template_declaration({value_template_parameter(std_types().bool_,
                                                                        store_text("Defaulted"))}));
    }

    auto append(bool checked) -> NodeId {
        auto const source{
            template_type(named_type("View", NameOrigin::enclosing), {named("ReadOnly")})};
        auto const copy{template_call(name("append_view"), {literal(checked)}, {named("source")})};
        return operation(checked ? "append" : "unchecked_append",
                         std_types().void_,
                         {parameter(source, "source")},
                         {expr_stmt(copy)},
                         FunctionReceiver::unqualified,
                         template_declaration({value_template_parameter(std_types().bool_,
                                                                        store_text("ReadOnly"))}));
    }

    auto append_view(CppIR& ir) -> NodeId {
        auto const source{
            template_type(named_type("View", NameOrigin::enclosing), {named("ReadOnly")})};
        auto const available{binary(BinaryOperator::Subtract, named("capacity_"), named("first"))};
        auto const remaining{binary(BinaryOperator::Subtract, named("max_size_"), named("first"))};
        auto const within_limit{binary(BinaryOperator::LessEqual, named("count"), remaining)};
        auto const require{
            named_type("ioj::require", NameOrigin::global, {store_text("ioj/require.h")})};
        auto const end{binary(BinaryOperator::Add, named("first"), named("count"))};
        auto const grow{
            if_stmt(binary(BinaryOperator::Greater, named("count"), available),
                    save_nodes({
                        expr_stmt(call(
                            require, {within_limit, string_literal("Table reservation exceeded")})),
                        expr_stmt(call(name("unchecked_grow"), {end})),
                    }))};
        auto const fits{assertion(binary(BinaryOperator::LessEqual, named("count"), available))};

        auto const copy{raw(R"(auto const& [source_size, ...sources]{source};
auto const& [base, rows, committed, limit, ...columns]{*this};
auto const [length, ...destinations]{View<false>{count, (columns + first)...}};
(std::uninitialized_copy_n(sources, count, destinations), ...);)")};
        ir.set_scope_bindings(copy,
                              std::array{store_text("source_size"),
                                         store_text("sources"),
                                         store_text("base"),
                                         store_text("rows"),
                                         store_text("committed"),
                                         store_text("limit"),
                                         store_text("columns"),
                                         store_text("length"),
                                         store_text("destinations")});

        return operation(
            "append_view",
            std_types().void_,
            {parameter(decorate_type(source, "", " const&"), "source")},
            {variable("auto const", "count", member_call(named("source"), "size")),
             if_stmt(binary(BinaryOperator::Equal, named("count"), literal(0)),
                     save_nodes({return_stmt()})),
             blank_line(),
             variable("auto const", "first", named("size_")),
             if_stmt(named("Checked"), save_nodes({grow}), true, save_nodes({fits})),
             blank_line(),
             copy,
             blank_line(),
             expr_stmt(binary(BinaryOperator::Assign, named("size_"), end))},
            FunctionReceiver::unqualified,
            template_declaration(
                {value_template_parameter(std_types().bool_, store_text("Checked")),
                 value_template_parameter(std_types().bool_, store_text("ReadOnly"))}));
    }

    auto remove_at_swap() -> NodeId {
        return operation(
            "unchecked_remove_at_swap",
            std_types().void_,
            {parameter("this auto&", "self"), parameter(std_types().u32, "index")},
            {raw("auto& [base, rows, committed, limit, ...columns]{self};"),
             assertion(binary(BinaryOperator::Less, named("index"), named("rows"))),
             blank_line(),
             variable("auto const", "last", unary(UnaryOperator::PrefixDecrement, named("rows"))),
             if_stmt(binary(BinaryOperator::NotEqual, named("index"), named("last")),
                     save_nodes({raw("((columns[index] = columns[last]), ...);")}))});
    }
};

} // namespace

auto lower_soa_declaration(LoweringContext& ctx, TypeId schema) -> DeclarationEmission {
    return SoaLowering{ctx.ir}.lower(ctx, schema);
}

} // namespace lispb::cpp::detail
