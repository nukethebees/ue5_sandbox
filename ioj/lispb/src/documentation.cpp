#include "documentation.h"

#include <lispb/compilation.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/publication_options.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lispb {
namespace {

auto documentation_roots(Diagnostics& diagnostics,
                         schema::TypeGraph const& graph,
                         std::span<StringId const> roots) -> ErrorOr<std::vector<schema::TypeId>> {
    using Result = ErrorOr<std::vector<schema::TypeId>>;

    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    std::vector<schema::TypeId> records;

    for (auto const root : roots) {
        auto const before{records.size()};

        for (auto const type : graph.types()) {
            auto const record{graph.source_declaration(type)};
            if (record.value && record.kind() == lispb::LanguageKeyword::record &&
                store.records.s7_projection[record] &&
                store.records.s7_projection[record]->tag == root) {
                records.push_back(type);
            }
        }

        if (before == records.size()) {
            return err<Result>(diagnostics.add<DiagnosticKind::unknown_documentation_root>(
                {}, strings.view(root)));
        }
    }

    return ok<Result>(std::move(records));
}

auto scheme_reference(schema::TypeGraph const& graph, std::vector<schema::TypeId> records)
    -> std::string {
    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    auto const& fields{store.child_occurrences};
    std::string result{"# Scheme settings reference\n"};

    for (std::size_t index{}; index < records.size(); ++index) {
        auto const type{records[index]};
        auto const record{graph.source_declaration(type)};

        result += "\n## `";
        result += strings.view(store.records.s7_projection[record]->tag);
        result += "`\n\n| Member | Type | Enum values |\n| --- | --- | --- |\n";

        for (auto const& path : graph.definitions().records.arguments[graph.definition(type)]) {
            auto const member{path.member};
            if (path.kind == schema::ArgumentKind::excluded) {
                continue;
            }

            auto const& key{path.key};

            auto const occurrence{graph.resolved(path.module, fields.type[member])};
            auto const member_type{graph.occurrences().type[occurrence]};

            result += store.records.s7_projection[record]->positional ? "| `" : "| `:";
            result += key + "` | `";
            result += strings.view(graph.name(member_type));
            result += "` |";

            auto const enumeration{graph.source_declaration(member_type)};
            if (enumeration.value && enumeration.kind() == lispb::LanguageKeyword::record &&
                store.records.s7_projection[enumeration] &&
                std::find(records.begin(), records.end(), member_type) == records.end()) {
                records.push_back(member_type);
            }

            if (enumeration.value && enumeration.kind() == lispb::LanguageKeyword::enum_) {
                for (auto const value : store.items(store.enums.values[enumeration])) {
                    result += " `'";
                    result += strings.view(store.enumerators.serialized_name[value].value_or(
                        store.enumerators.name[value]));
                    result += '`';
                }
            }

            result += " |\n";
        }
    }

    return result;
}

} // namespace

auto publication_options(Project const& project, ProjectModuleId target) -> PublicationOptions {
    PublicationOptions publication{.path_base = project.root,
                                   .output_root = project.output_path(target),
                                   .entry = std::string{project.module_name(target)}};
    auto const count{project.module_count()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const module{ProjectModuleId{index}};
        publication.entries.emplace(project.module_name(module));
        auto root{project.output_path(module)};
        if (!std::ranges::contains(publication.output_roots, root)) {
            publication.output_roots.push_back(std::move(root));
        }
    }

    return publication;
}

void collect_cpp_artifacts(Compilation& compilation, std::span<cpp::GeneratedFile> rendered) {
    for (auto& file : rendered) {
        compilation.add_text(std::move(file.path), std::move(file.content));
    }
}

auto generate_constructors(Diagnostics& diagnostics,
                           Compilation& compilation,
                           Project const& project,
                           schema::TypeGraph const& graph,
                           StringId path) -> DiagnosticId {
    using Result = DiagnosticId;

    if (path.value) {
        auto constructors{cpp::scheme_constructors(diagnostics, graph)};
        RETURN_IF_ERROR(constructors);
        compilation.add_text(project.strings().view(path), std::move(*constructors));
    }

    return {};
}

auto generate_documentation(Diagnostics& diagnostics,
                            Compilation& compilation,
                            Project const& project,
                            ProjectModuleId target,
                            schema::TypeGraph const& graph) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const documentation{project.documentation.view().resolve()};
    auto const count{documentation.num()};

    for (std::uint32_t i{}; i < count; ++i) {
        if (documentation.targets()[i] != target) {
            continue;
        }

        auto const range{documentation.roots()[i]};
        auto const roots{std::span{project.documentation_roots}.subspan(range.offset, range.count)};
        auto records_result{documentation_roots(diagnostics, graph, roots)};
        RETURN_IF_ERROR(records_result);
        auto records{std::move(*records_result)};

        std::filesystem::path path{project.strings().view(documentation.paths()[i])};
        if (!path.empty()) {
            compilation.add_text(std::move(path), scheme_reference(graph, std::move(records)));
        }

        return {};
    }

    return {};
}
}
