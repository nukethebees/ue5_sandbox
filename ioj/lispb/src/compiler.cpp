#include <lispb/compiler.h>

#include "kernel/file_lowering.h"
#include "kernel/semantic_analysis.h"
#include "schema_analysis.h"
#include "slate/lowering.h"
#include "slate/semantic_analysis.h"

#include "lispb/rooted_path.h"
#include <lispb/format_expansion.h>
#include <lispb/generator.h>
#include <lispb/material_compiler.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/temporary_string_scope.h>
#include <material_gen/MaterialIR.h>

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

static auto documentation_roots(schema::TypeGraph const& graph, std::span<StringId const> roots)
    -> std::vector<schema::TypeId> {
    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    std::vector<schema::TypeId> records;
    for (auto const root : roots) {
        auto const before{records.size()};
        for (auto const type : graph.types()) {
            auto const record{graph.source_declaration(type)};
            if (record.value && record.kind() == lispb::DeclarationKind::record &&
                store.records.s7_tag[record] == root) {
                records.push_back(type);
            }
        }

        if (before == records.size()) {
            throw std::invalid_argument{
                std::format("Unknown documentation root: {}", strings.view(root))};
        }
    }

    return records;
}

static auto scheme_reference(schema::TypeGraph const& graph, std::vector<schema::TypeId> records)
    -> std::string {
    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    auto const& fields{store.child_occurrences};
    std::string result{"# Scheme settings reference\n"};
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

            std::string key{strings.view(options.name.value ? options.name : fields.name[member])};
            if (!options.name.value) {
                std::replace(key.begin(), key.end(), '_', '-');
            }

            auto const occurrence{graph.resolved(path.module, fields.type[member])};
            auto const member_type{graph.occurrences().type[occurrence]};
            result += store.records.s7_positional[record] ? "| `" : "| `:";
            result += key + "` | `";
            result += strings.view(graph.name(member_type));
            result += "` |";
            auto const enumeration{graph.source_declaration(member_type)};
            if (enumeration.value && enumeration.kind() == lispb::DeclarationKind::record &&
                store.records.s7_tag[enumeration] &&
                std::find(records.begin(), records.end(), member_type) == records.end()) {
                records.push_back(member_type);
            }

            if (enumeration.value && enumeration.kind() == lispb::DeclarationKind::enumeration) {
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
    : manifest_{lispb::manifest_schema_version,
                lispb::TypeRegistry{storage_.registered_types},
                storage_.declarations,
                {}}
    , types_{storage_.declarations, storage_.cpp_types}
    , cpp_{storage_.strings, storage_.cpp_types}
    , kernel_{storage_.strings} {}

void Compiler::reset_compilation() {
    stage_ = Stage::empty;
    storage_.diagnostics.clear();
    output_ = {};
    declarations_.clear();
    lowered_.clear();
    files_.clear();
    kernel_analyses_.clear();
    slate_sources_.clear();
    material_sources_.clear();
    documentation_records_.clear();
    documentation_path_.clear();
    materials_.clear();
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

struct SelectedDeclaration {
    lispb::BindingId binding;
    ProjectModuleId module;
};
struct EntryForms {
    std::vector<SelectedDeclaration> declarations;
    std::vector<SelectedDeclaration> registry;
    std::vector<lispb::SourceFileId> files;
    std::vector<std::filesystem::path> dependencies;
};

auto evaluate_entry(lispb::Syntax& syntax, Project const& project, ProjectModuleId entry)
    -> EntryForms {
    auto& evaluator{syntax.evaluator()};
    std::vector<lispb::HandleRange> exports(project.module_count());
    std::vector<lispb::BindingId> exported;
    std::map<lispb::BindingId, ProjectModuleId> owners;
    EntryForms result;
    result.files.resize(project.module_count());
    auto const type_symbol{syntax.strings().intern("type")};
    auto registry{project.find_module(project.strings().view(project.registry(entry)))};
    for (auto module : project.closure(entry)) {
        auto const& path{project.source(module)};
        auto display{path.lexically_relative(project.root)};
        auto file{syntax.sources().load(path, display.generic_string())};
        result.files[module.value] = file;
        auto roots{lispb::read_forms(syntax, file)};
        result.dependencies.push_back(path);
        std::vector<lispb::FormId> body;
        std::vector<lispb::FormId> export_names;
        std::vector<SelectedDeclaration> selected;
        auto select = [&](lispb::BindingId id) {
            if (evaluator.binding(id).kind == lispb::BindingKind::declaration &&
                !std::ranges::contains(selected, id, &SelectedDeclaration::binding)) {
                selected.push_back({id, owners.at(id)});
            }
        };
        for (auto form : syntax.forms(roots)) {
            auto kind{syntax.head_keyword(form)};
            if (kind == LanguageKeyword::export_names) {
                export_names.append_range(syntax.children(form).subspan(1));
            } else if (kind == LanguageKeyword::import_names) {
                if (syntax.children(form).size() < 3) {
                    syntax.fail(form, "expected (import module name ...)");
                }
                auto provider{
                    project.find_module(syntax.text(syntax.child(form, 1), "import module"))};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    syntax.fail(form, "import requires a direct manifest dependency");
                }
                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};
                for (auto requested : syntax.children(form).subspan(2)) {
                    auto name{syntax.identifier(requested, "import name")};
                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        syntax.fail(requested,
                                    std::format("module '{}' does not export '{}'",
                                                project.module_name(*provider),
                                                syntax.strings().view(name)));
                    }
                    evaluator.import(file, *found, requested);
                    select(*found);
                }
            } else {
                body.push_back(form);
            }
        }
        auto forms{lispb::expand_forms(syntax, syntax.range(body))};
        for (std::size_t index{}; index < forms.count; ++index) {
            auto form{syntax.forms(forms)[index]};
            auto head{syntax.head(form)};
            auto const word{syntax.head_keyword(form)};
            if (((!word || !is_declaration_form(*word)) &&
                 syntax.head_symbol(form) != type_symbol) ||
                syntax.children(form).size() < 2) {
                syntax.fail(form, std::format("unknown top-level LispB declaration '{}'", head));
            }
            auto name{syntax.identifier(syntax.child(form, 1), "declaration name")};
            auto id{evaluator.bind(file, name, lispb::BindingKind::declaration, form)};
            owners.emplace(id, module);
            select(id);
        }
        auto start{static_cast<std::uint32_t>(exported.size())};
        for (auto form : export_names) {
            auto id{evaluator.lookup(file, syntax.identifier(form, "export name"))};
            if (!id) {
                syntax.fail(form, "cannot export an unbound name");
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

auto Compiler::analyze(Project const& project,
                       ProjectModuleId const target,
                       std::filesystem::path const& build_root) -> CompiledTarget& {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto& compilation{output_.compilation};
    auto const output{resolve(project.output_path(target), project.root, build_root)};
    compilation.dependencies.append_range(project.dependencies);
    auto& syntax{storage_.syntax};
    auto selected{evaluate_entry(syntax, project, target)};
    compilation.dependencies.append_range(selected.dependencies);
    SchemaAnalyzer schemas{syntax};
    auto const type_symbol{syntax.strings().intern("type")};
    for (auto declaration : selected.registry) {
        auto form{syntax.evaluator().binding(declaration.binding).form};
        auto [name, type]{schemas.analyze_type_definition(form, manifest_.types)};
        if (!manifest_.types.bind(name, type)) {
            syntax.fail(form, "duplicate registry type");
        }
    }
    auto const material_outputs{project.material_outputs.view().resolve()};
    auto const material_output_count{material_outputs.num()};
    std::set<StringId> material_names;
    std::vector<std::string> schema_owners;
    for (auto declaration : selected.declarations) {
        auto const& path{project.source(declaration.module)};
        auto input{path.lexically_relative(project.root)};
        auto file{selected.files[declaration.module.value]};
        auto form{syntax.evaluator().binding(declaration.binding).form};
        auto head{syntax.head(form)};
        if (syntax.head_symbol(form) == type_symbol) {
            if (!std::ranges::contains(
                    selected.registry, declaration.binding, &SelectedDeclaration::binding)) {
                schemas.analyze_type_definition(form, manifest_.types);
            }
            continue;
        }
        auto owner{std::format(
            "{} {}",
            project.module_name(declaration.module),
            syntax.strings().view(syntax.evaluator().binding(declaration.binding).name))};
        auto const kind{syntax.head_keyword(form)};
        if (!kind) {
            syntax.fail(form, std::format("unknown top-level LispB declaration '{}'", head));
        }
        switch (*kind) {
            default:
                syntax.fail(form, "expected a top-level declaration");
            case LanguageKeyword::schema_module:
            case LanguageKeyword::settings_module:
            case LanguageKeyword::umbrella_module:
                schema_owners.push_back(owner);
                manifest_.modules.push_back(schemas.analyze_module(storage_.declarations, form));
                break;
            case LanguageKeyword::kernel_module: {
                auto const index{kernel_.modules.size()};
                lispb::kernel::analyze_declarations(
                    syntax, kernel_, file, syntax.range(std::array{form}));
                kernel_analyses_.push_back(lispb::kernel::analyze(
                    syntax, kernel_, lispb::kernel::ModuleId{static_cast<std::uint32_t>(index)}));
                declarations_.push_back({*kind, kernel_analyses_.size() - 1, owner});
                break;
            }
            case LanguageKeyword::widget_class:
            case LanguageKeyword::widget_library:
                lispb::slate::analyze_declarations(syntax, syntax.range(std::array{form}), slate_);
                declarations_.push_back({*kind, slate_sources_.size(), owner});
                slate_sources_.push_back(input.generic_string());
                break;
            case LanguageKeyword::material: {
                if (syntax.children(form).size() < 2) {
                    syntax.fail(form, "expected material name");
                }
                auto name{syntax.identifier(syntax.child(form, 1), "material name")};
                if (!material_names.insert(name).second) {
                    syntax.fail(form,
                                std::format("duplicate material declaration '{}'",
                                            syntax.strings().view(name)));
                }
                std::filesystem::path destination{std::string{syntax.strings().view(name)} +
                                                  ".smat"};
                for (std::uint32_t i{}; i < material_output_count; ++i) {
                    if (material_outputs.names()[i] != name) {
                        continue;
                    }
                    auto const owner_module{material_outputs.targets()[i]};
                    if (owner_module == target || owner_module == declaration.module) {
                        destination = project.strings().view(material_outputs.paths()[i]);
                        if (owner_module == target) {
                            break;
                        }
                    }
                }
                auto& material{materials_.emplace_back(storage_.strings)};
                analyze_material_declaration(
                    syntax, file, form, material, compilation, path, project.unreal_project_root);
                declarations_.push_back({*kind, material_sources_.size(), owner});
                material_sources_.push_back({
                    file,
                    path.lexically_relative(project.unreal_project_root).generic_string(),
                    project.imports(declaration.module).empty()
                        ? MaterialHashSource::source_text
                        : MaterialHashSource::imported_graph,
                    std::move(destination),
                });
                break;
            }
        }
    }
    for (std::uint32_t i{}; i < material_output_count; ++i) {
        if (material_outputs.targets()[i] == target &&
            !material_names.contains(material_outputs.names()[i])) {
            throw std::invalid_argument{
                std::format("no material declaration for artifact '{}'",
                            project.strings().view(material_outputs.paths()[i]))};
        }
    }

    if (!manifest_.modules.empty()) {
        types_ = schema::resolve_type_graph(manifest_);
        for (std::size_t index{}; index < manifest_.modules.size(); ++index) {
            declarations_.push_back(
                {LanguageKeyword::schema_module, index, std::move(schema_owners[index])});
        }
    }

    auto const documentation{project.documentation.view().resolve()};
    auto const count{documentation.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (documentation.targets()[i] == target) {
            auto const range{documentation.roots()[i]};
            documentation_records_ = documentation_roots(
                types_, std::span{project.documentation_roots}.subspan(range.offset, range.count));
            documentation_path_ = project.strings().view(documentation.paths()[i]);
            break;
        }
    }
    output_.publication = {.path_base = project.root,
                           .output_root = output,
                           .entry = std::string{project.module_name(target)}};
    for (std::uint32_t index{}; index < project.module_count(); ++index) {
        auto const module{ProjectModuleId{index}};
        output_.publication.entry_registries.emplace(
            project.module_name(module), project.strings().view(project.registry(module)));
        auto root{resolve(project.output_path(module), project.root, build_root)};
        if (!std::ranges::contains(output_.publication.output_roots, root)) {
            output_.publication.output_roots.push_back(std::move(root));
        }
    }
    stage_ = Stage::analyzed;
    return output_;
}

void Compiler::lower() {
    if (stage_ == Stage::empty) {
        throw std::logic_error{"Lowering requires a successfully analyzed entry"};
    }
    stage_ = Stage::analyzed;
    TemporaryStringScope temporary_strings{storage_.strings};
    cpp_.clear();
    files_.clear();
    lowered_.clear();
    auto const count{declarations_.size()};
    for (std::size_t owner{}; owner < count; ++owner) {
        auto const& declaration{declarations_[owner]};
        auto const first{files_.size()};
        switch (declaration.kind) {
            case LanguageKeyword::kernel_module:
                files_.append_range(
                    lispb::kernel::lower_files(cpp_, kernel_, kernel_analyses_[declaration.index]));
                break;
            case LanguageKeyword::widget_class:
            case LanguageKeyword::widget_library:
                files_.push_back(lispb::slate::lower(
                    slate_sources_[declaration.index],
                    storage_.sources,
                    slate_,
                    lispb::slate::DeclarationId{static_cast<std::uint32_t>(declaration.index)},
                    cpp_));
                break;
            case LanguageKeyword::schema_module:
                files_.append_range(lispb::cpp::schema_files(
                    cpp_,
                    lispb::cpp::lower_schema_module(
                        cpp_, manifest_, types_, manifest_.modules[declaration.index])));
                break;
            case LanguageKeyword::material:
                lowered_.push_back({ArtifactKind::binary, declaration.index, owner});
                break;
            default:
                std::unreachable();
        }
        for (auto index{first}; index < files_.size(); ++index) {
            lowered_.push_back({ArtifactKind::text, index, owner});
        }
    }
    stage_ = Stage::lowered;
}

auto Compiler::generate() -> CompiledTarget& {
    if (stage_ != Stage::lowered) {
        throw std::logic_error{"Generation requires a successfully lowered entry"};
    }
    TemporaryStringScope temporary_strings{storage_.strings};
    auto rendered{lispb::cpp::render_files(cpp_, files_)};
    lispb::cpp::format_files(rendered, output_.publication.path_base);
    Compilation compilation;
    for (auto const& artifact : lowered_) {
        if (artifact.kind == ArtifactKind::binary) {
            auto const& source{material_sources_[artifact.index]};
            generate_material(materials_[artifact.index],
                              compilation,
                              storage_.sources.text(source.file),
                              source.path,
                              source.destination,
                              source.hash_source);
        } else {
            auto& file{rendered[artifact.index]};
            compilation.add_text(std::move(file.path), std::move(file.content));
        }
        compilation.owners.push_back(declarations_[artifact.declaration].owner);
    }
    if (!documentation_path_.empty()) {
        compilation.add_text(documentation_path_, scheme_reference(types_, documentation_records_));
        compilation.owners.push_back(std::format("{} :artifact", output_.publication.entry));
    }
    compilation.dependencies = std::move(output_.compilation.dependencies);
    output_.compilation = std::move(compilation);
    return output_;
}

auto Compiler::compile(Project const& project,
                       ProjectModuleId target,
                       std::filesystem::path const& build_root) -> CompiledTarget& {
    analyze(project, target, build_root);
    lower();
    return generate();
}

auto Compiler::dump_material(Project const& project,
                             ProjectModuleId const target,
                             std::filesystem::path const& build_root) -> std::string {
    analyze(project, target, build_root);
    if (materials_.size() != 1) {
        throw std::invalid_argument{"dump-ir requires exactly one material declaration"};
    }
    return dump_material_ir(materials_.front());
}

auto Compiler::expand(Project const& project, ProjectModuleId const target) -> std::string {
    reset_compilation();
    TemporaryStringScope temporary_strings{storage_.strings};
    auto& syntax{storage_.syntax};
    auto selected{evaluate_entry(syntax, project, target)};
    std::vector<lispb::FormId> forms;
    for (auto declaration : selected.declarations) {
        forms.push_back(syntax.evaluator().binding(declaration.binding).form);
    }
    return lispb::format_expansion(syntax, syntax.range(forms));
}

} // namespace lispb
