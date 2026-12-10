#include <lispb/compiler.h>

#include "schema_parser.h"

#include "lispb/compile_mode.h"
#include "lispb/rooted_path.h"
#include <codegen/format_expansion.h>
#include <codegen/generator.h>
#include <codegen/schema/schema_version.h>
#include <codegen/schema/top_level_form.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/source_expansion.h>
#include <codegen/sexpr/syntax.h>
#include <codegen/source_loader.h>
#include <kernel_codegen/compiler.h>
#include <lispb/material_compiler.h>
#include <lispb/project.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/target_id.h>
#include <lispb/temporary_string_scope.h>
#include <material_gen/MaterialIR.h>
#include <slate_codegen/compiler.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace lispb {

static auto scheme_reference(schema::TypeGraph const& graph, std::span<StringId const> roots)
    -> std::string {
    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    auto const& fields{store.child_occurrences};
    std::string result{"# Scheme settings reference\n"};
    std::vector<schema::TypeId> records;
    for (auto const root : roots) {
        auto const before{records.size()};
        for (auto const type : graph.types()) {
            auto const record{graph.source_declaration(type)};
            if (record.value && record.kind() == codegen::DeclarationKind::record &&
                store.records.s7_tag[record] == root) {
                records.push_back(type);
            }
        }

        if (before == records.size()) {
            throw std::invalid_argument{
                std::format("Unknown documentation root: {}", strings.view(root))};
        }
    }

    for (std::size_t index{}; index < records.size(); ++index) {
        auto const type{records[index]};
        auto const record{graph.source_declaration(type)};

        result += "\n## `";
        result += strings.view(*store.records.s7_tag[record]);
        result += "`\n\n| Member | Type | Enum values |\n| --- | --- | --- |\n";
        for (auto const path : schema::record_fields(graph, graph.module(type), record)) {
            auto const member{path.member};
            auto const& options{fields.s7[member]};
            if (options.flags.exclude()) {
                continue;
            }

            std::string key{strings.view(options.name.value_or(fields.name[member]))};
            if (!options.name) {
                std::replace(key.begin(), key.end(), '_', '-');
            }

            auto const occurrence{graph.resolved(path.module, fields.type[member])};
            auto const member_type{graph.occurrences().type[occurrence]};
            result += store.records.s7_positional[record] ? "| `" : "| `:";
            result += key + "` | `";
            result += strings.view(graph.name(member_type));
            result += "` |";
            auto const enumeration{graph.source_declaration(member_type)};
            if (enumeration.value && enumeration.kind() == codegen::DeclarationKind::record &&
                store.records.s7_tag[enumeration] &&
                std::find(records.begin(), records.end(), member_type) == records.end()) {
                records.push_back(member_type);
            }

            if (enumeration.value && enumeration.kind() == codegen::DeclarationKind::enumeration) {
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

Compiler::Compiler()
    : manifest_{codegen::manifest_schema_version,
                lispb::codegen::TypeRegistry{storage_.registered_types},
                storage_.declarations,
                {}}
    , types_{storage_.declarations, storage_.cpp_types}
    , cpp_{storage_.strings, storage_.cpp_types}
    , kernel_{storage_.strings}
    , material_{storage_.strings} {}

void Compiler::reset_compilation() {
    storage_.diagnostics.clear();
    output_ = {};
    material_ = material_synth::MaterialIR{storage_.strings};
    slate_ = {};
    kernel_.clear();
    cpp_.clear();
    types_ = schema::TypeGraph{storage_.declarations, storage_.cpp_types};
    manifest_.modules.clear();
    manifest_.types.clear();
    storage_.registered_types.clear();
    storage_.declarations.clear();
    storage_.syntax.clear();
    storage_.sources.clear_expansions();
    storage_.strings.reset_temporary();
    storage_.cpp_types.clear();
    storage_.sources.refresh();
}

auto Compiler::compile(Project const& project,
                       TargetId const target,
                       std::filesystem::path const& build_root,
                       CompileMode const mode) -> CompiledTarget& {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto const emit{mode == CompileMode::generate};
    auto& compilation{output_.compilation};
    auto const output{resolve(project.output_path(target), project.root, build_root)};
    compilation.dependencies.append_range(project.dependencies);
    auto const types_path{project.types(target)};
    if (!types_path.empty()) {
        auto registry{codegen::load_type_registry(storage_, project.root / types_path)};
        manifest_.types = registry.types;
        for (auto file : registry.sources) {
            compilation.dependencies.emplace_back(storage_.sources.path(file));
        }
    }

    auto directories{project.include_directories(target)};
    for (auto& directory : directories) {
        directory = project.root / directory;
    }
    auto& syntax{storage_.syntax};
    codegen::sexpr::Parser parser{syntax};
    std::set<StringId> material_names;
    std::size_t declaration_count{};
    for (auto const& input : project.sources(target)) {
        auto path{project.root / input};
        auto file{storage_.sources.load(path, input.filename().generic_string())};
        auto source{codegen::sexpr::expand_source(syntax, file, path, directories)};
        compilation.dependencies.append_range(source.dependencies);
        for (std::uint32_t index{}; index < source.forms.count; ++index) {
            auto form{syntax.forms(source.forms)[index]};
            auto head{syntax.head(form)};
            ++declaration_count;
            auto const kind{codegen::try_parse_serialized_top_level_form(head)};
            if (!kind) {
                parser.fail(form, std::format("unknown top-level LispB declaration '{}'", head));
            }
            using enum codegen::TopLevelForm;
            switch (*kind) {
                case schema_module:
                case settings_module:
                case umbrella_module:
                    manifest_.modules.push_back(
                        codegen::SchemaParser{syntax}.parse_module(storage_.declarations, form));
                    break;
                case kernel_module:
                    kernel_codegen::compile_declarations(syntax,
                                                         kernel_,
                                                         cpp_,
                                                         compilation,
                                                         file,
                                                         syntax.range(std::array{form}),
                                                         emit);
                    break;
                case widget_class:
                case widget_library:
                    slate_codegen::compile_declarations(syntax,
                                                        slate_,
                                                        cpp_,
                                                        compilation,
                                                        input.generic_string(),
                                                        syntax.range(std::array{form}),
                                                        emit);
                    break;
                case material: {
                    if (syntax.children(form).size() < 2) {
                        parser.fail(form, "expected material name");
                    }
                    auto name{parser.identifier(syntax.child(form, 1), "material name")};
                    if (!material_names.insert(name).second) {
                        parser.fail(form,
                                    std::format("duplicate material declaration '{}'",
                                                syntax.strings().view(name)));
                    }
                    std::filesystem::path destination{std::string{syntax.strings().view(name)} +
                                                      ".smat"};
                    for (auto const& artifact : project.material_outputs) {
                        if (artifact.target == target && artifact.name == name) {
                            destination = artifact.path;
                        }
                    }
                    material_ = material_synth::MaterialIR{storage_.strings};
                    compile_material(syntax,
                                     file,
                                     form,
                                     material_,
                                     compilation,
                                     path,
                                     project.unreal_project_root,
                                     destination,
                                     source.dependencies.size() > 1,
                                     emit);
                    break;
                }
            }
        }
    }
    for (auto const& artifact : project.material_outputs) {
        if (artifact.target == target && !material_names.contains(artifact.name)) {
            throw std::invalid_argument{std::format("no material declaration for artifact '{}'",
                                                    artifact.path.generic_string())};
        }
    }

    if (!manifest_.modules.empty()) {
        types_ = schema::resolve_type_graph(manifest_);
        if (emit) {
            auto files{
                codegen::render_modules(cpp_, codegen::lower_modules(cpp_, manifest_, types_))};
            for (auto& file : files) {
                compilation.add_text(
                    std::move(file.path), std::move(file.content), file.format_generated);
            }
            auto const documentation{
                std::ranges::find(project.documentation, target, &Project::Documentation::target)};
            if (documentation != project.documentation.end()) {
                compilation.add_text(
                    documentation->path, scheme_reference(types_, documentation->roots), false);
            }
        }
    }
    output_.publication = {.path_base = project.root,
                           .output_root = output,
                           .track_outputs =
                               declaration_count == 0 || material_names.size() < declaration_count};
    material_count_ = material_names.size();
    return output_;
}

auto Compiler::dump_material(Project const& project,
                             TargetId const target,
                             std::filesystem::path const& build_root) -> std::string {
    compile(project, target, build_root, CompileMode::validate);
    if (material_count_ != 1) {
        throw std::invalid_argument{"dump-ir requires exactly one material declaration"};
    }
    return dump_material_ir(material_);
}

auto Compiler::expand(Project const& project, TargetId const target) -> std::string {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto directories{project.include_directories(target)};
    for (auto& directory : directories) {
        directory = project.root / directory;
    }
    std::string result;
    for (auto const& input : project.sources(target)) {
        auto path{project.root / input};
        auto file{storage_.sources.load(path, input.filename().generic_string())};
        auto source{codegen::sexpr::expand_source(storage_.syntax, file, path, directories)};
        if (!result.empty()) {
            result += '\n';
        }
        result += codegen::format_expansion(storage_.syntax, source.forms);
    }
    return result;
}

} // namespace lispb
