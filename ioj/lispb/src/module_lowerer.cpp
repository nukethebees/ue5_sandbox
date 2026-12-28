#include "cpp_export.h"
#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "s7_exports.h"
#include "type_layouts.h"
#include <ioj/enum_array.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

class ModuleLowering : public CppIRBuilder {
  public:
    explicit ModuleLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Module emission
    /* **************************************** */
    auto lower_declaration(detail::LoweringContext& ctx, Constants const& constants, TypeId type)
        -> ErrorOr<detail::DeclarationEmission> {
        switch (type.kind()) {
            case TypeKind::Record:
                if (!ctx.graph.records().packed[type.record().value()]) {
                    return detail::lower_record(ctx, constants, type);
                }
                [[fallthrough]];
            case TypeKind::IntegerScalar:
            case TypeKind::TaggedUnion:
                return detail::lower_packed_value(ctx, type);
            case TypeKind::EnumArray:
                return enum_array(ctx, type);
            case TypeKind::Enumeration:
                return detail::lower_enum(ctx, type);
            default:
                std::unreachable();
        }
    }

    auto enum_array(detail::LoweringContext& ctx, TypeId array) -> detail::DeclarationEmission {
        auto const& arrays{ctx.graph.enum_arrays()};
        auto const row{array.enum_array().value()};
        auto const index{ctx.resolve(arrays.index_type[row])};
        auto const value{ctx.resolve(arrays.value_type[row])};
        auto const alias{
            template_type(named_type("ioj::EnumArray", NameOrigin::global, {"ioj/enum_array.h"}),
                          {value, index})};
        return {.header = {using_declaration(pascal_case(ctx.text(ctx.graph.name(array))), alias)}};
    }
};

} // namespace

auto ModuleLowerer::lower_modules(CppExport output,
                                  TypeLayouts layouts,
                                  S7Exports const& exports,
                                  Constants const& constants)
    -> ErrorOr<std::vector<CppFileDefinition>> {
    using Result = ErrorOr<std::vector<CppFileDefinition>>;
    for (auto const type : exports.types) {
        if (output.owner(type) == HeaderId{}) {
            return err<Result>(diagnostics.add<DiagnosticKind::MissingCppOwner>(
                {}, ir.strings.view(graph.name(type)), "S7 export"));
        }
    }

    ModuleLowering emitter{ir};
    detail::LoweringContext ctx{
        ir, diagnostics, graph, {}, std::move(output), std::move(layouts), {}};
    auto& headers{ctx.output.headers};
    auto const header_count{headers.size()};
    std::vector<std::vector<detail::DeclarationEmission>> emissions(header_count);
    std::vector<TypeId> requested;
    for (std::size_t row{}; row < header_count; ++row) {
        auto& declarations{headers[row].declarations};
        requested.append_range(declarations);
        emissions[row].reserve(declarations.size());
        declarations.clear();
    }

    ioj::EnumArray<std::vector<std::uint8_t>, TypeKind> completed;
    auto const kind_count{completed.size()};
    for (std::size_t i{}; i < kind_count; ++i) {
        auto const kind{static_cast<TypeKind>(i)};
        completed[kind].resize(graph.count(kind));
    }

    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& rows{completed[type.kind()]};
        auto const row{type.metadata_row()};
        assert(row < rows.size());
        if (rows[row]) {
            return {};
        }

        auto const owner{ctx.output.owner(type)};
        ctx.header = owner;
        detail::DeclarationEmission emission;
        std::vector<detail::PhysicalColumn> columns;
        if (type.kind() == TypeKind::Table) {
            ASSIGN_OR_RETURN(columns, detail::resolve_soa_columns(ctx, type));
        } else {
            ASSIGN_OR_RETURN(emission, emitter.lower_declaration(ctx, constants, type));
        }

        auto const required{std::exchange(ctx.required, {})};
        for (auto dependency : required) {
            RETURN_IF_ERROR(self(self, dependency));
        }

        if (type.kind() == TypeKind::Table) {
            ctx.header = owner;
            ASSIGN_OR_RETURN(emission, detail::lower_soa_declaration(ctx, type, columns));
        }

        emissions[owner.value].push_back(std::move(emission));
        headers[owner.value].declarations.push_back(type);
        rows[row] = 1;
        return {};
    };

    for (auto type : requested) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    // Check explicit alignment even on mappings unused by physical columns.
    for (auto type : graph.types()) {
        if (type.kind() == TypeKind::Record &&
            ctx.layouts.alignment_kind(type) == AlignmentKind::Explicit) {
            RETURN_IF_ERROR(
                ctx.layouts.resolve(diagnostics, ir.strings, graph, type, ctx.spelling(type)));
        }
    }

    std::vector<CppFileDefinition> result;
    for (std::uint32_t row{}; row < header_count; ++row) {
        ctx.header = HeaderId{row};
        for (auto& file :
             detail::assemble_module(ctx, headers[row].file, emissions[row], exports)) {
            result.push_back(std::move(file));
        }
    }

    return ok<Result>(std::move(result));
}

} // namespace lispb::cpp
