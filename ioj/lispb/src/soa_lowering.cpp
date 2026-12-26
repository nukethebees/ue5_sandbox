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
#include <lispb/cpp/template_id.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/cpp/variable_flags.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/soas.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class SoaLowering : public CppIRBuilder {
    static constexpr std::size_t column_reservation{2ull << 30};
    static constexpr std::size_t commitment_granularity{64ull << 10};
    static constexpr std::size_t max_columns{1024};
    static constexpr std::size_t max_alignment{64};
    static constexpr std::size_t staggering_increment{64};
    static_assert((max_columns - 1) * staggering_increment < commitment_granularity);
    static_assert(column_reservation % commitment_granularity == 0);

  public:
    explicit SoaLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    static auto flatten(LoweringContext& ctx,
                        TypeId schema,
                        std::string_view owner,
                        std::string const& prefix,
                        std::vector<PhysicalColumn>& columns) -> DiagnosticId {
        using Result = DiagnosticId;
        auto const& soas{ctx.graph.soas()};
        for (auto const member : soas.members(schema)) {
            auto const path{prefix + snake_case(ctx.text(soas.column_name[member]))};
            auto const type{soas.column_type[member]};
            if (type.kind() == TypeKind::Table) {
                RETURN_IF_ERROR(flatten(ctx, type, owner, path + "_", columns));
                continue;
            }

            auto const ordinal{columns.size()};
            if (ordinal >= max_columns) {
                return ctx.diagnostics.add<DiagnosticKind::InvalidTableLayout>(
                    {},
                    std::format("table '{}' column '{}'", owner, path),
                    std::format("more than {} physical columns", max_columns));
            }

            columns.push_back({path + "_",
                               ctx.resolve(type),
                               type,
                               {},
                               ordinal * column_reservation,
                               ordinal * staggering_increment});
        }

        return {};
    }

    static auto resolve_storage(LoweringContext& ctx,
                                std::string_view owner,
                                std::span<PhysicalColumn> columns) -> ErrorOr<std::uint32_t> {
        using Result = ErrorOr<std::uint32_t>;
        auto maximum{column_reservation};
        for (auto& column : columns) {
            std::string_view path{column.field};
            path.remove_suffix(1);
            auto const context{std::format("table '{}' column '{}'", owner, path)};
            ASSIGN_OR_RETURN(
                column.layout,
                ctx.output.resolve_layout(
                    ctx.diagnostics, ctx.graph, ctx.ir.types, column.logical, context));

            auto const invalid = [&](std::string_view reason) {
                return err<Result>(ctx.diagnostics.add<DiagnosticKind::InvalidTableLayout>(
                    {},
                    context,
                    std::format("'{}' {}", ctx.text(ctx.graph.name(column.logical)), reason)));
            };
            auto const [size, alignment]{column.layout};
            if (!size || !alignment || size % alignment) {
                return invalid("has invalid size or alignment");
            }
            if (alignment > max_alignment || staggering_increment % alignment ||
                commitment_granularity % alignment) {
                return invalid(
                    std::format("requires unsupported alignment of {} bytes", alignment));
            }

            auto const usable{(column_reservation - column.padding) / size};
            if (!usable) {
                return invalid("does not fit in the staggered column region");
            }
            maximum = std::min(maximum, usable);
        }

        if (!std::in_range<std::uint32_t>(maximum)) {
            return err<Result>(ctx.diagnostics.add<DiagnosticKind::InvalidTableLayout>(
                {}, std::format("table '{}'", owner), "row capacity exceeds uint32_t"));
        }

        return static_cast<std::uint32_t>(maximum);
    }

    auto lower(LoweringContext& ctx, TypeId schema, std::span<PhysicalColumn> columns)
        -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;
        auto const table{ctx.text(ctx.graph.name(schema))};
        auto const owner{pascal_case(table)};
        auto const maximum{resolve_storage(ctx, table, columns)};
        RETURN_IF_ERROR(maximum);

        NodeListBuilder members;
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
        members.add(insertion());
        members.add(blank_line());
        members.add(remove_at_swap());
        members.add(blank_line());
        members.add(
            operation("reset",
                      std_types().void_,
                      {},
                      {expr_stmt(binary(BinaryOperator::Assign, named("size_"), literal(0)))}));
        members.add(blank_line());
        for (auto const& column : columns) {
            members.append(pointer_accessors(column));
            members.add(blank_line());
        }

        members.add(access(LanguageKeyword::Private));
        members.append(storage_constants());
        members.add(blank_line());
        members.add(take_storage());
        members.add(blank_line());
        members.add(column_padding());
        members.add(blank_line());
        members.add(column_extent());
        members.add(blank_line());
        members.add(initialise_storage());
        members.add(blank_line());
        members.add(unchecked_grow());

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

        return DeclarationEmission{
            .header = {add_record({
                .name = name(owner),
                .children = members.build(),
                .dependencies = {
                    store_text("new"), store_text("type_traits"), store_text("utility")},
            })},
            .static_checks = column_assertions(ctx.ir, columns),
        };
    }

  private:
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

    auto pointer_accessors(PhysicalColumn const& column) -> Nodes {
        std::string_view accessor{column.field};
        accessor.remove_suffix(1);

        auto const self{named("self")};
        auto const first{named("first")};
        auto const bounds{binary(BinaryOperator::LessEqual, first, member_access(self, "size_"))};
        auto const offset{binary(BinaryOperator::Add, member_call(self, accessor), first)};
        return {
            operation(accessor,
                      decorate_type(column.type, "", "*"),
                      {},
                      {return_stmt(named(column.field))}),
            operation(accessor,
                      decorate_type(column.type, "", " const*"),
                      {},
                      {return_stmt(named(column.field))},
                      FunctionReceiver::const_),
            operation(accessor,
                      intern_type("auto"),
                      {parameter("this auto&", "self"), parameter(std_types().u32, "first")},
                      {assertion(bounds), return_stmt(offset)}),
        };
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

    auto numeric_max(CppTypeId type) -> Expr {
        auto const limits{template_type(
            named_type("std::numeric_limits", NameOrigin::global, {store_text("limits")}), {type})};
        return call(scope_name(limits, "max"));
    }

    auto storage_constants() -> Nodes {
        auto const type{intern_type("auto")};
        auto const memory{named_type(
            "ioj::memory", NameOrigin::global, {store_text("ioj/memory/virtual_region.h")})};
        return {
            constexpr_member(type,
                             store_text("commitment_unit"),
                             scope_member(memory, "commitment_granularity")),
            constexpr_member(type, store_text("max_bytes"), numeric_max(std_types().size_t)),
            constexpr_member(type, store_text("max_rows"), numeric_max(std_types().u32)),
            constexpr_member(
                type,
                store_text("max_padding"),
                binary(BinaryOperator::Subtract, named("commitment_unit"), literal(1))),
        };
    }

    auto column_assertions(CppIR& ir, std::span<PhysicalColumn const> columns) -> Nodes {
        NodeListBuilder checks;
        auto const soa_column{type_reference(
            named_type("ioj::SoaColumn", NameOrigin::global, {store_text("ioj/soa_column.h")}))};
        auto const count{columns.size()};
        for (std::size_t i{}; i < count; ++i) {
            auto const& column{columns[i]};
            if (std::ranges::any_of(columns.first(i), [&](PhysicalColumn const& previous) {
                    return previous.type == column.type &&
                           previous.layout.size == column.layout.size &&
                           previous.layout.alignment == column.layout.alignment;
                })) {
                continue;
            }

            auto const check{template_id(soa_column, {type_reference(column.type)})};
            checks.add(static_assertion(ir.dependent_reference(check)));
            checks.add(static_assertion(
                binary(BinaryOperator::Equal, size_of(column.type), literal(column.layout.size))));
            checks.add(static_assertion(binary(
                BinaryOperator::Equal, align_of(column.type), literal(column.layout.alignment))));
        }

        return checks.build();
    }

    auto column_padding() -> NodeId {
        constexpr VariableOptions local{.flags = VariableFlags{false, true}};
        auto const element{named_type("T", NameOrigin::enclosing)};
        auto const maximum{named_type("std::max", NameOrigin::global, {store_text("algorithm")})};
        auto const stride{template_call(type_reference(maximum),
                                        {type_reference(std_types().size_t)},
                                        {literal(64), align_of(element)})};
        auto const remainder{
            binary(BinaryOperator::Modulo, named("commitment_unit"), named("stride"))};
        auto const slots{binary(BinaryOperator::Divide, named("commitment_unit"), named("stride"))};
        auto const slot{binary(BinaryOperator::Modulo, named("ordinal"), slots)};

        return operation("column_padding",
                         std_types().size_t,
                         {parameter(std_types().size_t, "ordinal")},
                         {variable(intern_type("auto"), name("stride"), stride, local),
                          static_assertion(binary(BinaryOperator::Equal, remainder, literal(0))),
                          blank_line(),
                          return_stmt(binary(BinaryOperator::Multiply, slot, named("stride")))},
                         FunctionReceiver::static_,
                         template_declaration({type_template_parameter(store_text("T"))}),
                         FunctionDefinition::constexpr_function);
    }

    auto column_extent() -> NodeId {
        auto const stride{size_of(named_type("T", NameOrigin::enclosing))};
        auto const overhead{binary(BinaryOperator::Multiply, literal(2), named("max_padding"))};
        auto const available{binary(BinaryOperator::Subtract, named("max_bytes"), overhead)};
        auto const fits{binary(BinaryOperator::LessEqual,
                               stride,
                               binary(BinaryOperator::Divide, available, named("max_rows")))};
        auto const bytes{binary(BinaryOperator::Add,
                                named("padding"),
                                binary(BinaryOperator::Multiply, named("rows"), stride))};

        auto const units{binary(BinaryOperator::Divide,
                                binary(BinaryOperator::Add, named("bytes"), named("max_padding")),
                                named("commitment_unit"))};

        return operation(
            "column_extent",
            std_types().size_t,
            {parameter(std_types().size_t, "padding"), parameter(std_types().u32, "rows")},
            {static_assertion(fits),
             blank_line(),
             variable("auto const", "bytes", bytes),
             return_stmt(binary(BinaryOperator::Multiply, units, named("commitment_unit")))},
            FunctionReceiver::static_,
            template_declaration({type_template_parameter(store_text("T"))}),
            FunctionDefinition::constexpr_function);
    }

    auto initialise_storage() -> NodeId {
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
    column = std::launder(reinterpret_cast<T*>(start + padding));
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
             variable("auto*", "cursor", named("base")),
             raw(R"(template for (auto* column : {columns...}) {
    using T = std::remove_pointer_t<decltype(column)>;
    auto const padding{column_padding<T>(ordinal++)};
    auto const previous{old_capacity == 0 ? 0 : column_extent<T>(padding, old_capacity)};
    auto const next{column_extent<T>(padding, required)};
    if (next > previous) {
        ioj::memory::commit_bytes(cursor + previous, next - previous);
    }

    usable = std::min(usable, (next - padding) / sizeof(T));
    cursor += column_extent<T>(padding, limit);
})"),
             blank_line(),
             expr_stmt(binary(BinaryOperator::Assign,
                              named("committed"),
                              static_cast_expr(std_types().u32, named("usable"))))});
    }

    auto insertion() -> NodeId {
        auto const available{binary(BinaryOperator::Subtract, named("capacity_"), named("first"))};
        auto const end{binary(BinaryOperator::Add, named("first"), named("count"))};

        return operation("unchecked_add_uninitialised",
                         std_types().u32,
                         {parameter(std_types().u32, "count")},
                         {variable("auto const", "first", named("size_")),
                          assertion(binary(BinaryOperator::LessEqual, named("count"), available)),
                          blank_line(),
                          expr_stmt(binary(BinaryOperator::Assign, named("size_"), end)),
                          return_stmt(named("first"))});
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

auto resolve_soa_columns(LoweringContext& ctx, TypeId schema)
    -> ErrorOr<std::vector<PhysicalColumn>> {
    using Result = ErrorOr<std::vector<PhysicalColumn>>;
    std::vector<PhysicalColumn> columns;
    RETURN_IF_ERROR(
        SoaLowering::flatten(ctx, schema, ctx.text(ctx.graph.name(schema)), {}, columns));
    return columns;
}

auto lower_soa_declaration(LoweringContext& ctx, TypeId schema, std::span<PhysicalColumn> columns)
    -> ErrorOr<DeclarationEmission> {
    return SoaLowering{ctx.ir}.lower(ctx, schema, columns);
}

} // namespace lispb::cpp::detail
