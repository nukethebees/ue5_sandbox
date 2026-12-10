#include <lispb/compiler.h>

#include "schema_parser.h"

#include "lispb/compile_mode.h"
#include "lispb/rooted_path.h"
#include <codegen/format_expansion.h>
#include <codegen/generator.h>
#include <codegen/schema/file_form.h>
#include <codegen/schema/schema_version.h>
#include <codegen/schema/top_level_form.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/evaluator.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <kernel_codegen/compiler.h>
#include <lispb/material_compiler.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/temporary_string_scope.h>
#include <material_gen/MaterialIR.h>
#include <slate_codegen/compiler.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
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

namespace {
namespace sx = codegen::sexpr;
struct SelectedDeclaration {
    sx::BindingId binding;
    ProjectModuleId module;
};
struct EntryForms {
    std::vector<SelectedDeclaration> declarations;
    std::vector<SelectedDeclaration> registry;
    std::vector<sx::SourceFileId> files;
    std::vector<std::filesystem::path> dependencies;
};

auto evaluate_entry(sx::Syntax& syntax, Project const& project, ProjectModuleId entry)
    -> EntryForms {
    sx::Parser parser{syntax};
    auto& evaluator{syntax.evaluator()};
    std::vector<sx::HandleRange> exports(project.module_count());
    std::vector<sx::BindingId> exported;
    std::map<sx::BindingId, ProjectModuleId> owners;
    EntryForms result;
    result.files.resize(project.module_count());
    auto registry{project.find_module(project.strings().view(project.module(entry).registry))};
    for (auto module : project.closure(entry)) {
        auto const& path{project.module(module).source};
        auto display{path.lexically_relative(project.root)};
        auto file{syntax.sources().load(path, display.generic_string())};
        result.files[module.value] = file;
        auto roots{sx::read_forms(syntax, file)};
        result.dependencies.push_back(path);
        std::vector<sx::FormId> body;
        std::vector<sx::FormId> export_names;
        std::vector<std::optional<sx::BindingId>> declarations;
        std::vector<SelectedDeclaration> selected;
        auto select = [&](sx::BindingId id) {
            if (evaluator.binding(id).kind == sx::BindingKind::declaration &&
                !std::ranges::contains(selected, id, &SelectedDeclaration::binding)) {
                selected.push_back({id, owners.at(id)});
            }
        };
        for (auto form : syntax.forms(roots)) {
            auto kind{codegen::try_parse_serialized_file_form(syntax.head(form))};
            if (kind == codegen::FileForm::export_names) {
                export_names.append_range(syntax.children(form).subspan(1));
            } else if (kind == codegen::FileForm::import_names) {
                if (syntax.children(form).size() < 3) {
                    parser.fail(form, "expected (import module name ...)");
                }
                auto provider{
                    project.find_module(parser.text(syntax.child(form, 1), "import module"))};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    parser.fail(form, "import requires a direct manifest dependency");
                }
                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};
                for (auto requested : syntax.children(form).subspan(2)) {
                    auto name{parser.identifier(requested, "import name")};
                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        parser.fail(requested,
                                    std::format("module '{}' does not export '{}'",
                                                project.module_name(*provider),
                                                syntax.strings().view(name)));
                    }
                    evaluator.import(file, *found, requested);
                    select(*found);
                }
            } else {
                body.push_back(form);
                if (kind == codegen::FileForm::macro || kind == codegen::FileForm::definition) {
                    continue;
                }

                auto head{syntax.head(form)};
                if (syntax.children(form).size() >= 2 &&
                    (codegen::try_parse_serialized_top_level_form(head) || head == "type")) {
                    auto name{parser.identifier(syntax.child(form, 1), "declaration name")};
                    declarations.push_back(
                        evaluator.bind(file, name, sx::BindingKind::declaration, form));
                } else {
                    declarations.emplace_back();
                }
            }
        }
        auto forms{sx::expand_forms(syntax, syntax.range(body))};
        assert(forms.count == declarations.size());
        for (std::size_t index{}; index < forms.count; ++index) {
            auto form{syntax.forms(forms)[index]};
            auto head{syntax.head(form)};
            if ((!codegen::try_parse_serialized_top_level_form(head) && head != "type") ||
                syntax.children(form).size() < 2) {
                parser.fail(form, std::format("unknown top-level LispB declaration '{}'", head));
            }
            auto name{parser.identifier(syntax.child(form, 1), "declaration name")};
            auto id{declarations[index]
                        ? *declarations[index]
                        : evaluator.bind(file, name, sx::BindingKind::declaration, form)};
            evaluator.set_declaration(id, form);
            owners.emplace(id, module);
            select(id);
        }
        auto start{static_cast<std::uint32_t>(exported.size())};
        for (auto form : export_names) {
            auto id{evaluator.lookup(file, parser.identifier(form, "export name"))};
            if (!id) {
                parser.fail(form, "cannot export an unbound name");
            }
            exported.push_back(*id);
        }
        exports[module.value] = {start, static_cast<std::uint32_t>(exported.size()) - start};
        if (registry == module) {
            result.registry = selected;
        }
        if (module == entry) {
            result.declarations = std::move(selected);
        }
    }
    return result;
}
}

auto Compiler::compile(Project const& project,
                       ProjectModuleId const target,
                       std::filesystem::path const& build_root,
                       CompileMode const mode) -> CompiledTarget& {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto const emit{mode == CompileMode::generate};
    auto& compilation{output_.compilation};
    auto const output{resolve(project.output_path(target), project.root, build_root)};
    compilation.dependencies.append_range(project.dependencies);
    auto& syntax{storage_.syntax};
    codegen::sexpr::Parser parser{syntax};
    auto selected{evaluate_entry(syntax, project, target)};
    compilation.dependencies.append_range(selected.dependencies);
    for (auto declaration : selected.registry) {
        auto form{syntax.evaluator().binding(declaration.binding).form};
        auto [name,
              type]{codegen::SchemaParser{syntax}.parse_type_definition(form, manifest_.types)};
        if (!manifest_.types.bind(name, type)) {
            parser.fail(form, "duplicate registry type");
        }
    }
    std::set<StringId> material_names;
    std::vector<std::string> schema_owners;
    for (auto declaration : selected.declarations) {
        auto const& path{project.module(declaration.module).source};
        auto input{path.lexically_relative(project.root)};
        auto file{selected.files[declaration.module.value]};
        auto form{syntax.evaluator().binding(declaration.binding).form};
        auto head{syntax.head(form)};
        if (head == "type") {
            continue;
        }
        auto owner{std::format(
            "{} {}",
            project.module_name(declaration.module),
            syntax.strings().view(syntax.evaluator().binding(declaration.binding).name))};
        auto const kind{codegen::try_parse_serialized_top_level_form(head)};
        if (!kind) {
            parser.fail(form, std::format("unknown top-level LispB declaration '{}'", head));
        }
        using enum codegen::TopLevelForm;
        switch (*kind) {
            case schema_module:
            case settings_module:
            case umbrella_module:
                schema_owners.push_back(owner);
                manifest_.modules.push_back(
                    codegen::SchemaParser{syntax}.parse_module(storage_.declarations, form));
                break;
            case kernel_module:
                kernel_codegen::compile_declarations(
                    syntax, kernel_, cpp_, compilation, file, syntax.range(std::array{form}), emit);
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
                    if ((artifact.target == target || artifact.target == declaration.module) &&
                        artifact.name == name) {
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
                                 !project.imports(declaration.module).empty(),
                                 emit);
                break;
            }
        }
        compilation.owners.resize(compilation.artifacts.size(), owner);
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
            for (std::size_t index{}; index < manifest_.modules.size(); ++index) {
                auto lowered{codegen::lower_schema_module(
                    cpp_, manifest_, types_, manifest_.modules[index])};
                for (auto& file : codegen::render_modules(cpp_, lowered)) {
                    compilation.add_text(
                        std::move(file.path), std::move(file.content), file.format_generated);
                    compilation.owners.push_back(schema_owners[index]);
                }
            }
            auto const documentation{
                std::ranges::find(project.documentation, target, &Project::Documentation::target)};
            if (documentation != project.documentation.end()) {
                compilation.add_text(
                    documentation->path, scheme_reference(types_, documentation->roots), false);
                compilation.owners.push_back(
                    std::format("{} :artifact", project.module_name(target)));
            }
        }
    }
    output_.publication = {.path_base = project.root,
                           .output_root = output,
                           .entry = std::string{project.module_name(target)}};
    for (std::uint32_t index{}; index < project.module_count(); ++index) {
        auto root{resolve(project.output_path(ProjectModuleId{index}), project.root, build_root)};
        if (!std::ranges::contains(output_.publication.output_roots, root)) {
            output_.publication.output_roots.push_back(std::move(root));
        }
    }
    material_count_ = material_names.size();
    return output_;
}

auto Compiler::dump_material(Project const& project,
                             ProjectModuleId const target,
                             std::filesystem::path const& build_root) -> std::string {
    compile(project, target, build_root, CompileMode::validate);
    if (material_count_ != 1) {
        throw std::invalid_argument{"dump-ir requires exactly one material declaration"};
    }
    return dump_material_ir(material_);
}

auto Compiler::expand(Project const& project, ProjectModuleId const target) -> std::string {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto& syntax{storage_.syntax};
    auto selected{evaluate_entry(syntax, project, target)};
    std::vector<codegen::sexpr::FormId> forms;
    for (auto declaration : selected.declarations) {
        forms.push_back(syntax.evaluator().binding(declaration.binding).form);
    }
    return codegen::format_expansion(syntax, syntax.range(forms));
}

} // namespace lispb
