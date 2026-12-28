#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_implementation_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/unary_operator.h>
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
    // Vary higher address bits between regions and cache sets within them (ARCHITECTURE.md).
    static constexpr std::size_t column_stride{column_reservation + commitment_granularity};
    static constexpr std::size_t staggering_increment{64};
    static constexpr std::size_t max_columns{1024};
    static constexpr std::size_t max_alignment{64};
    static_assert((max_columns - 1) * staggering_increment < commitment_granularity);
    static_assert(column_reservation % commitment_granularity == 0);
    static_assert(column_stride % commitment_granularity == 0);

    struct CommitmentGroup {
        std::size_t element_size;
        std::size_t max_padding;
        std::vector<std::size_t> ordinals;
    };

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
                               ordinal * column_stride,
                               ordinal * staggering_increment});
        }

        return {};
    }

    static auto resolve_storage(LoweringContext& ctx,
                                std::string_view owner,
                                std::span<PhysicalColumn> columns,
                                std::vector<CommitmentGroup>& groups) -> ErrorOr<std::uint32_t> {
        using Result = ErrorOr<std::uint32_t>;
        auto const count{columns.size()};
        for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
            auto& column{columns[ordinal]};
            std::string_view path{column.field};
            path.remove_suffix(1);
            auto const context{std::format("table '{}' column '{}'", owner, path)};
            ASSIGN_OR_RETURN(column.layout,
                             ctx.output.resolve_layout(ctx.diagnostics,
                                                       ctx.ir.strings,
                                                       ctx.graph,
                                                       ctx.ir.types,
                                                       column.logical,
                                                       context));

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

            if (size > column_reservation - column.padding) {
                return invalid("does not fit in the staggered column region");
            }

            auto const group{std::ranges::find(groups, size, &CommitmentGroup::element_size)};
            if (group == groups.end()) {
                groups.push_back({size, column.padding, {ordinal}});
            } else {
                group->max_padding = std::max(group->max_padding, column.padding);
                group->ordinals.push_back(ordinal);
            }
        }

        auto maximum{column_reservation};
        for (auto const& group : groups) {
            auto const limit{(column_reservation - group.max_padding) / group.element_size};
            maximum = std::min(maximum, limit);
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
        std::vector<CommitmentGroup> groups;
        auto const maximum{resolve_storage(ctx, table, columns, groups)};
        RETURN_IF_ERROR(maximum);

        auto const& standard{ctx.ir.types.standard_types()};
        NodeListBuilder members;
        members.add(add_function({.name = name(owner),
                                  .kind = FunctionKind::constructor,
                                  .implementation = {.kind = FunctionImplementationKind::defaulted},
                                  .exception_kind = FunctionExceptionKind::noexcept_}));
        members.add(blank_line());
        members.append(special_members(ctx.ir, owner));
        members.add(blank_line());
        members.add(row_count(standard, "size"));
        members.add(row_count(standard, "capacity"));
        members.add(operation(standard,
                              "max_size",
                              standard.u32,
                              {},
                              {return_stmt(literal(*maximum))},
                              FunctionReceiver::static_,
                              FunctionDefinition::constexpr_function));

        members.add(blank_line());
        members.add(reserve(standard));
        members.add(blank_line());

        auto const size{named("size")};
        auto const set_size{expr_stmt(binary(BinaryOperator::Assign, named("size_"), size))};
        members.add(operation(standard,
                              "resize_uninitialised",
                              standard.void_,
                              {parameter(standard.u32, "size")},
                              {expr_stmt(call(name("reserve"), {size})), set_size}));
        members.add(blank_line());
        members.add(
            operation(standard,
                      "unchecked_resize",
                      standard.void_,
                      {parameter(standard.u32, "size")},
                      {assertion(binary(BinaryOperator::LessEqual, size, named("capacity_"))),
                       blank_line(),
                       set_size}));
        members.add(blank_line());

        members.add(insertion(standard));
        members.add(blank_line());
        members.add(remove_at_swap(standard));
        members.add(blank_line());
        members.add(
            operation(standard,
                      "reset",
                      standard.void_,
                      {},
                      {expr_stmt(binary(BinaryOperator::Assign, named("size_"), literal(0)))}));
        members.add(blank_line());
        for (auto const& column : columns) {
            members.append(pointer_accessors(standard, column));
            members.add(blank_line());
        }

        members.add(access(LanguageKeyword::Private));
        members.append(storage_constants(standard, columns.size()));
        members.add(blank_line());
        members.add(take_storage(standard, owner, columns));
        members.add(blank_line());
        members.add(initialise_storage(standard, columns));
        members.add(blank_line());
        members.add(unchecked_grow(standard, columns, groups));

        members.add(blank_line());
        members.add(instance_member(byte_pointer(), "base_", named("nullptr")));
        members.add(instance_member(standard.u32, "size_", literal(0u)));
        members.add(instance_member(standard.u32, "capacity_", literal(0u)));
        members.add(blank_line());
        for (auto const& column : columns) {
            members.add(instance_member(
                decorate_type(column.type, "", "*"), column.field, named("nullptr")));
        }

        return DeclarationEmission{
            .header = {add_record({
                .name = name(owner),
                .children = members.build(),
            })},
            .static_checks = column_assertions(ctx.ir, columns),
        };
    }

  private:
    auto raw(std::string_view body) -> NodeId { return raw_lines(std::array{store_text(body)}); }

    auto byte_pointer() -> CppTypeId {
        auto const byte{named_type("std::byte", NameOrigin::global, {"cstddef"})};
        return decorate_type(byte, "", "*");
    }

    auto operation(StandardTypes const& standard,
                   std::string_view function,
                   CppTypeId result,
                   std::vector<FunctionParameterId> parameters,
                   Nodes body,
                   FunctionReceiver receiver = FunctionReceiver::unqualified,
                   FunctionFlags flags = {}) -> NodeId {
        auto const kind{result == standard.void_ || result == intern_type("auto")
                            ? FunctionKind::ordinary
                            : FunctionKind::trailing_return};
        return add_function({.name = name(function),
                             .return_type = result,
                             .kind = kind,
                             .parameters = std::move(parameters),
                             .implementation = {.body = std::move(body)},
                             .exception_kind = FunctionExceptionKind::noexcept_,
                             .receiver = receiver,
                             .flags = flags});
    }

    auto row_count(StandardTypes const& standard, std::string const& field) -> NodeId {
        return operation(standard,
                         field,
                         standard.u32,
                         {},
                         {return_stmt(named(field + "_"))},
                         FunctionReceiver::const_);
    }

    auto pointer_accessors(StandardTypes const& standard, PhysicalColumn const& column) -> Nodes {
        std::string_view accessor{column.field};
        accessor.remove_suffix(1);

        auto const self{named("self")};
        auto const first{named("first")};
        auto const bounds{binary(BinaryOperator::LessEqual, first, member_access(self, "size_"))};
        auto const offset{binary(BinaryOperator::Add, member_call(self, accessor), first)};
        return {
            operation(standard,
                      accessor,
                      decorate_type(column.type, "", "*"),
                      {},
                      {return_stmt(named(column.field))}),
            operation(standard,
                      accessor,
                      decorate_type(column.type, "", " const*"),
                      {},
                      {return_stmt(named(column.field))},
                      FunctionReceiver::const_),
            operation(standard,
                      accessor,
                      intern_type("auto"),
                      {parameter("this auto&", "self"), parameter(standard.u32, "first")},
                      {assertion(bounds), return_stmt(offset)}),
        };
    }

    auto special_members(CppIR& ir, std::string const& owner) -> Nodes {
        auto const destructor{
            raw("~" + owner + "() noexcept { ioj::memory::release_bytes(base_); }")};
        ir.set_scope_bindings(destructor, {});

        auto const type{named_type(owner, NameOrigin::enclosing)};
        auto const reference{decorate_type(type, "", "&")};
        auto const copy_source{decorate_type(type, "", " const&")};
        auto const move_source{decorate_type(type, "", "&&")};
        auto const release{named_type(
            "ioj::memory::release_bytes", NameOrigin::global, {"ioj/memory/virtual_region.h"})};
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
            operation(ir.types.standard_types(),
                      "operator=",
                      reference,
                      {parameter(move_source, "other")},
                      {if_stmt(distinct,
                               save_nodes({expr_stmt(call(release, {named("base_")})),
                                           expr_stmt(transfer)})),
                       blank_line(),
                       return_stmt(unary(UnaryOperator::Dereference, named("this")))}),
        };
    }

    auto take_storage(StandardTypes const& standard,
                      std::string const& owner,
                      std::span<PhysicalColumn const> columns) -> NodeId {
        auto const exchange{named_type("std::exchange", NameOrigin::global, {"utility"})};
        auto const transfer = [&](std::string_view field) {
            auto const source{member_access(named("other"), field)};
            auto const value{call(exchange, {source, init_list({})})};
            return expr_stmt(binary(BinaryOperator::Assign, named(field), value));
        };

        NodeListBuilder body;
        body.add(transfer("base_"));
        body.add(transfer("size_"));
        body.add(transfer("capacity_"));
        for (auto const& column : columns) {
            body.add(transfer(column.field));
        }

        auto const type{named_type(owner, NameOrigin::enclosing)};
        return operation(standard,
                         "take_storage",
                         standard.void_,
                         {parameter(decorate_type(type, "", "&"), "other")},
                         body.build());
    }

    auto column_bytes(std::size_t count) -> Expr {
        auto const stride{named("column_stride")};
        if (count == 1) {
            return stride;
        }

        return binary(BinaryOperator::Multiply, literal(count), stride);
    }

    auto region_start(Expr base, PhysicalColumn const& column) -> Expr {
        if (!column.region_offset) {
            return base;
        }

        return binary(
            BinaryOperator::Add, base, column_bytes(column.region_offset / column_stride));
    }

    auto storage_constants(StandardTypes const& standard, std::size_t count) -> Nodes {
        auto const memory{
            named_type("ioj::memory", NameOrigin::global, {"ioj/memory/virtual_region.h"})};
        auto const unit{named("commitment_unit")};
        auto const region{named("column_reservation")};
        auto const total{count == 1 ? region
                                    : binary(BinaryOperator::Add, column_bytes(count - 1), region)};
        return {
            constexpr_member(intern_type("auto"),
                             "commitment_unit",
                             scope_member(memory, "commitment_granularity")),
            constexpr_member(standard.size_t, "column_reservation", literal(column_reservation)),
            constexpr_member(
                standard.size_t, "column_stride", binary(BinaryOperator::Add, region, unit)),
            constexpr_member(standard.size_t, "reservation_size", total),
        };
    }

    auto column_assertions(CppIR& ir, std::span<PhysicalColumn const> columns) -> Nodes {
        NodeListBuilder checks;
        auto const memory{
            named_type("ioj::memory", NameOrigin::global, {"ioj/memory/virtual_region.h"})};
        auto const unit{scope_member(memory, "commitment_granularity")};
        auto const page{scope_member(memory, "os_page_size")};
        checks.add(
            static_assertion(binary(BinaryOperator::Equal, unit, literal(commitment_granularity))));
        checks.add(
            static_assertion(binary(BinaryOperator::Equal,
                                    binary(BinaryOperator::Modulo, page, literal(max_alignment)),
                                    literal(0))));

        auto const soa_column{
            type_reference(named_type("ioj::SoaColumn", NameOrigin::global, {"ioj/soa_column.h"}))};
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

    auto initialise_storage(StandardTypes const& standard, std::span<PhysicalColumn const> columns)
        -> NodeId {
        auto const reserve_bytes{named_type(
            "ioj::memory::reserve_bytes", NameOrigin::global, {"ioj/memory/virtual_region.h"})};
        auto const launder{named_type("std::launder", NameOrigin::global, {"new"})};
        NodeListBuilder body;
        body.add(expr_stmt(binary(BinaryOperator::Assign,
                                  named("base_"),
                                  call(reserve_bytes, {named("reservation_size")}))));
        body.add(blank_line());
        for (auto const& column : columns) {
            auto start{region_start(named("base_"), column)};
            if (column.padding) {
                start = binary(BinaryOperator::Add, start, literal(column.padding));
            }

            auto const pointer{decorate_type(column.type, "", "*")};
            auto const cast{
                template_call(name("reinterpret_cast"), {type_reference(pointer)}, {start})};
            body.add(expr_stmt(
                binary(BinaryOperator::Assign, named(column.field), call(launder, {cast}))));
        }

        return operation(standard, "initialise_storage", standard.void_, {}, body.build());
    }

    auto reserve(StandardTypes const& standard) -> NodeId {
        auto const require{named_type("ioj::require", NameOrigin::global, {"ioj/require.h"})};
        auto const within_limit{
            binary(BinaryOperator::LessEqual, named("required"), call(name("max_size")))};

        return operation(
            standard,
            "reserve",
            standard.void_,
            {parameter(standard.u32, "required")},
            {raw("if (required > capacity_) [[unlikely]] {"),
             expr_stmt(call(require, {within_limit, string_literal("Table reservation exceeded")})),
             blank_line(),
             expr_stmt(call(name("unchecked_grow"), {named("required")})),
             raw("}")});
    }

    auto extent(StandardTypes const& standard,
                CommitmentGroup const& group,
                Expr rows,
                bool round_up) -> Expr {
        auto bytes{group.element_size == 1
                       ? static_cast_expr(standard.size_t, rows)
                       : binary(BinaryOperator::Multiply, rows, literal(group.element_size))};
        if (group.max_padding) {
            bytes = binary(BinaryOperator::Add, bytes, literal(group.max_padding));
        }

        if (!round_up) {
            return bytes;
        }

        auto const unit{named("commitment_unit")};
        auto const rounded{
            binary(BinaryOperator::Subtract, binary(BinaryOperator::Add, bytes, unit), literal(1))};
        auto const units{binary(BinaryOperator::Divide, rounded, unit)};
        return binary(BinaryOperator::Multiply, units, unit);
    }

    auto usable_rows(CommitmentGroup const& group, Expr next) -> Expr {
        auto bytes{next};
        if (group.max_padding) {
            bytes = binary(BinaryOperator::Subtract, bytes, literal(group.max_padding));
        }

        if (group.element_size == 1) {
            return bytes;
        }

        return binary(BinaryOperator::Divide, bytes, literal(group.element_size));
    }

    auto unchecked_grow(StandardTypes const& standard,
                        std::span<PhysicalColumn const> columns,
                        std::span<CommitmentGroup const> groups) -> NodeId {
        auto const group_count{groups.size()};
        auto const heterogeneous{group_count > 1};
        auto const suffix = [&](CommitmentGroup const& group) {
            return heterogeneous ? std::format("_{}", group.element_size) : std::string{};
        };

        NodeListBuilder body;
        body.add(variable("auto const", "old_capacity", named("capacity_")));
        auto const old_capacity{named("old_capacity")};
        NodeListBuilder reconstruct;
        for (auto const& group : groups) {
            auto const previous{"previous" + suffix(group)};
            body.add(variable(standard.size_t, previous));

            auto const round_up{heterogeneous || commitment_granularity % group.element_size ||
                                group.max_padding % group.element_size};
            reconstruct.add(expr_stmt(binary(BinaryOperator::Assign,
                                             named(previous),
                                             extent(standard, group, old_capacity, round_up))));
        }

        body.add(blank_line());
        body.add(if_stmt(binary(BinaryOperator::Equal, old_capacity, literal(0u)),
                         save_nodes({expr_stmt(call(name("initialise_storage")))}),
                         false,
                         save_nodes(reconstruct.build())));
        body.add(blank_line());
        body.add(variable("auto* const", "base", named("base_")));

        auto const commit_bytes{named_type(
            "ioj::memory::commit_bytes", NameOrigin::global, {"ioj/memory/virtual_region.h"})};
        Expr capacity{};
        std::vector<Syntax> capacities;
        for (auto const& group : groups) {
            auto const tag{suffix(group)};
            auto const previous{named("previous" + tag)};
            auto const next{named("next" + tag)};
            auto const additional{named("additional" + tag)};
            body.add(variable(
                "auto const", "next" + tag, extent(standard, group, named("required"), true)));
            body.add(variable("auto const",
                              "additional" + tag,
                              binary(BinaryOperator::Subtract, next, previous)));

            NodeListBuilder commit;
            commit.add(variable("auto* const",
                                "start" + tag,
                                binary(BinaryOperator::Add, named("base"), previous)));
            commit.add(blank_line());
            auto const start{named("start" + tag)};
            for (auto const ordinal : group.ordinals) {
                auto const address{region_start(start, columns[ordinal])};
                commit.add(expr_stmt(call(commit_bytes, {address, additional})));
            }

            if (heterogeneous) {
                body.add(if_stmt(binary(BinaryOperator::Greater, additional, literal(0)),
                                 save_nodes(commit.build())));
            } else {
                body.append(commit.build());
            }

            body.add(blank_line());
            auto const usable{usable_rows(group, next)};
            if (heterogeneous) {
                capacities.push_back(usable);
            } else {
                capacity = usable;
            }
        }

        if (heterogeneous) {
            auto const minimum{named_type("std::min", NameOrigin::global, {"algorithm"})};
            capacity = group_count == 2 ? call(minimum, capacities)
                                        : call(minimum, {init_list(capacities)});
        }

        body.add(expr_stmt(binary(
            BinaryOperator::Assign, named("capacity_"), static_cast_expr(standard.u32, capacity))));
        return operation(standard,
                         "unchecked_grow",
                         standard.void_,
                         {parameter(standard.u32, "required")},
                         body.build());
    }

    auto insertion(StandardTypes const& standard) -> NodeId {
        auto const available{binary(BinaryOperator::Subtract, named("capacity_"), named("first"))};
        auto const end{binary(BinaryOperator::Add, named("first"), named("count"))};

        return operation(standard,
                         "unchecked_add_uninitialised",
                         standard.u32,
                         {parameter(standard.u32, "count")},
                         {variable("auto const", "first", named("size_")),
                          assertion(binary(BinaryOperator::LessEqual, named("count"), available)),
                          blank_line(),
                          expr_stmt(binary(BinaryOperator::Assign, named("size_"), end)),
                          return_stmt(named("first"))});
    }

    auto remove_at_swap(StandardTypes const& standard) -> NodeId {
        return operation(
            standard,
            "unchecked_remove_at_swap",
            standard.void_,
            {parameter("this auto&", "self"), parameter(standard.u32, "index")},
            {raw("auto& [base, rows, committed, ...columns]{self};"),
             assertion(binary(BinaryOperator::Less, named("index"), named("rows"))),
             blank_line(),
             variable("auto const", "last", unary(UnaryOperator::PrefixDecrement, named("rows"))),
             if_stmt(binary(BinaryOperator::NotEqual, named("index"), named("last")),
                     save_nodes({raw("template for (auto* column : {columns...}) {"),
                                 expr_stmt(binary(BinaryOperator::Assign,
                                                  subscript(named("column"), named("index")),
                                                  subscript(named("column"), named("last")))),
                                 raw("}")}))});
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
