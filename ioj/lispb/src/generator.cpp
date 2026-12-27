#include <lispb/generator.h>

#include "cpp_export.h"
#include "declaration_emission.h"
#include "format_generated.h"
#include "lowering.h"
#include "lowering_context.h"
#include "s7_export.h"
#include <ioj/enum_array.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/output_files.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <set>
#include <span>
#include <string>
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
    auto lower_declaration(detail::LoweringContext& ctx, TypeId type)
        -> ErrorOr<detail::DeclarationEmission> {
        switch (type.kind()) {
            case TypeKind::Record:
                if (!ctx.graph.records().packed[type.record().value()]) {
                    return detail::lower_record(ctx, type);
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
        auto const alias{template_type(
            named_type("ioj::EnumArray", NameOrigin::global, {store_text("ioj/enum_array.h")}),
            {value, index})};
        return {.header = {using_declaration(
                    store_text(pascal_case(ctx.text(ctx.graph.name(array)))), alias)}};
    }
};

} // namespace

auto ModuleLowerer::lower_modules(CppExport output, S7Exports const& exports)
    -> ErrorOr<std::vector<CppFileDefinition>> {
    using Result = ErrorOr<std::vector<CppFileDefinition>>;
    for (auto const type : exports.types) {
        if (output.owner(type) == HeaderId{}) {
            return err<Result>(diagnostics.add<DiagnosticKind::MissingCppOwner>(
                {}, ir.strings.view(graph.name(type)), "S7 export"));
        }
    }

    ModuleLowering emitter{ir};
    detail::LoweringContext ctx{ir, diagnostics, graph, {}, std::move(output), {}};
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

    enum class State : std::uint8_t { unvisited, active, completed };
    ioj::EnumArray<std::vector<State>, TypeKind> states;
    auto const kind_count{states.size()};
    for (std::size_t i{}; i < kind_count; ++i) {
        auto const kind{static_cast<TypeKind>(i)};
        states[kind].resize(graph.count(kind));
    }

    std::vector<TypeId> path;
    auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& rows{states[type.kind()]};
        auto const row{metadata_row(type)};
        assert(row < rows.size());
        auto& state{rows[row]};
        if (state == State::completed) {
            return {};
        }

        if (state == State::active) {
            std::string message;
            for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                message += ctx.spelling(*it) + " -> ";
            }
            message += ctx.spelling(type);
            return diagnostics.add<DiagnosticKind::CppCompleteDefinitionDependencyCycle>({},
                                                                                         message);
        }

        state = State::active;
        path.push_back(type);
        auto const owner{ctx.output.owner(type)};
        ctx.header = owner;
        detail::DeclarationEmission emission;
        std::vector<detail::PhysicalColumn> columns;
        if (type.kind() == TypeKind::Table) {
            ASSIGN_OR_RETURN(columns, detail::resolve_soa_columns(ctx, type));
        } else {
            ASSIGN_OR_RETURN(emission, emitter.lower_declaration(ctx, type));
        }

        auto const required{std::exchange(ctx.required, {})};
        for (auto dependency : required) {
            RETURN_IF_ERROR(self(self, dependency));
        }

        // Diagnose definition cycles before checking whether a column can be stored by value.
        if (type.kind() == TypeKind::Table) {
            ctx.header = owner;
            ASSIGN_OR_RETURN(emission, detail::lower_soa_declaration(ctx, type, columns));
        }

        emissions[owner.value].push_back(std::move(emission));
        headers[owner.value].declarations.push_back(type);
        path.pop_back();
        state = State::completed;
        return {};
    };

    for (auto type : requested) {
        RETURN_IF_ERROR(visit(visit, type));
    }

    // Check explicit alignment even on mappings unused by physical columns.
    for (auto type : graph.types()) {
        if (type.kind() == TypeKind::Record && ctx.output.representation(type).mapped_alignment) {
            RETURN_IF_ERROR(ctx.output.resolve_layout(
                diagnostics, ir.strings, graph, ir.types, type, ctx.spelling(type)));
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

auto ModuleRenderer::render_files(std::span<CppFileDefinition const> files)
    -> ErrorOr<OutputFiles> {
    using Result = ErrorOr<OutputFiles>;

    OutputFiles result;
    result.paths.reserve(files.size());
    result.contents.reserve(files.size());

    std::set<std::string> paths;
    CppRenderer renderer{ir, diagnostics};

    for (auto const& file : files) {
        auto path{std::filesystem::path{ir.strings.view(file.path)}.lexically_normal()};
        if (!paths.insert(output_path_key(path)).second) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, path.string()));
        }

        auto render_result{renderer.render(file)};
        RETURN_IF_ERROR(render_result);

        result.paths.push_back(std::move(path));
        result.contents.push_back(std::move(*render_result));
    }

    return ok<Result>(std::move(result));
}

auto FileFormatter::format_files(OutputFiles& files) -> DiagnosticId {
    using Result = DiagnosticId;

    ASSIGN_OR_RETURN(files.contents, detail::format_generated(diagnostics, files, project_root));
    return {};
}

} // namespace lispb::cpp
