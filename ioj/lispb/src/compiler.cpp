#include <lispb/compiler.h>

#include "schema_analysis.h"

#include <lispb/compilation.h>
#include <lispb/generator.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/temporary_string_scope.h>

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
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
            if (record.value && record.kind() == lispb::LanguageKeyword::record &&
                store.records.s7_projection[record] &&
                store.records.s7_projection[record]->tag == root) {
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
        result += strings.view(store.records.s7_projection[record]->tag);
        result += "`\n\n| Member | Type | Enum values |\n| --- | --- | --- |\n";
        for (auto const& path : graph.definitions().records.arguments[graph.definition(type)]) {
            auto const member{path.member};
            if (path.kind == schema::ArgumentKind::excluded) {
                continue;
            }

            auto const key{schema::scheme_field_name(graph, member)};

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

static void generate_documentation(Compilation& compilation,
                                   Project const& project,
                                   ProjectModuleId target,
                                   schema::TypeGraph const& graph) {
    auto const documentation{project.documentation.view().resolve()};
    auto const count{documentation.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (documentation.targets()[i] != target) {
            continue;
        }

        auto const range{documentation.roots()[i]};
        auto const roots{std::span{project.documentation_roots}.subspan(range.offset, range.count)};
        auto records{documentation_roots(graph, roots)};
        std::filesystem::path path{project.strings().view(documentation.paths()[i])};
        if (!path.empty()) {
            compilation.add_text(std::move(path), scheme_reference(graph, std::move(records)));
            compilation.owners.push_back(std::format("{} :artifact", project.module_name(target)));
        }
        return;
    }
}

Compiler::Compiler()
    : manifest_{
          lispb::manifest_schema_version, lispb::TypeRegistry{registered_types_}, declarations_, {}}
    , types_{declarations_, cpp_types_} {}

void Compiler::reset_compilation() {
    stage_ = Stage::empty;
    diagnostics_.clear();
    output_ = {};
    module_owners_.clear();
    lowered_.clear();
    files_.clear();
    ir_.clear();
    types_ = schema::TypeGraph{declarations_, cpp_types_};
    manifest_.modules.clear();
    manifest_.types.clear();
    registered_types_.clear();
    declarations_.clear();
    forms_.clear();
    tokens_.clear();
    sources_.clear_expansions();
    strings_.reset_temporary();
    cpp_types_.clear();
    sources_.refresh();
}

namespace {

struct SelectedDeclaration {
    lispb::BindingId binding;
    ProjectModuleId module;
};
struct EntryForms {
    std::vector<SelectedDeclaration> declarations;
    std::vector<SelectedDeclaration> registry;
};

auto evaluate_entry(Sources& sources,
                    Tokens& tokens,
                    Forms& forms,
                    Evaluator& evaluator,
                    Project const& project,
                    ProjectModuleId entry) -> EntryForms {
    std::vector<lispb::HandleRange> exports(project.module_count());
    std::vector<lispb::BindingId> exported;
    std::map<lispb::BindingId, ProjectModuleId> owners;
    EntryForms result;
    auto registry{project.find_module(project.strings().view(project.registry(entry)))};
    for (auto module : project.closure(entry)) {
        auto const& path{project.source(module)};
        auto display{path.lexically_relative(project.root)};
        auto file{sources.load(path, display.generic_string())};
        auto roots{lispb::read_forms(sources, tokens, forms, file)};
        std::vector<lispb::FormId> body;
        std::vector<lispb::FormId> export_names;
        std::vector<SelectedDeclaration> selected;
        auto select = [&](lispb::BindingId id) {
            if (evaluator.binding(id).kind == lispb::BindingKind::declaration &&
                !std::ranges::contains(selected, id, &SelectedDeclaration::binding)) {
                selected.push_back({id, owners.at(id)});
            }
        };
        for (auto form : forms.items(roots)) {
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::export_names) {
                export_names.append_range(forms.children(form).subspan(1));
            } else if (kind == LanguageKeyword::import_names) {
                if (forms.children(form).size() < 3) {
                    forms.fail(sources, tokens, form, "expected (import module name ...)");
                }
                auto provider{project.find_module(
                    forms.text(sources, tokens, forms.child(form, 1), "import module"))};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    forms.fail(
                        sources, tokens, form, "import requires a direct manifest dependency");
                }
                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};
                for (auto requested : forms.children(form).subspan(2)) {
                    auto name{forms.identifier(sources, tokens, requested, "import name")};
                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        forms.fail(sources,
                                   tokens,
                                   requested,
                                   std::format("module '{}' does not export '{}'",
                                               project.module_name(*provider),
                                               sources.strings().view(name)));
                    }
                    evaluator.import(sources, tokens, forms, file, *found, requested);
                    select(*found);
                }
            } else {
                body.push_back(form);
            }
        }
        auto expanded{lispb::expand_forms(sources, tokens, forms, evaluator, forms.range(body))};
        for (std::size_t index{}; index < expanded.count; ++index) {
            auto form{forms.items(expanded)[index]};
            auto head{forms.head(sources.strings(), tokens, form)};
            auto const word{forms.head_keyword(tokens, form)};
            if ((!word || !is_declaration_form(*word)) || forms.children(form).size() < 2) {
                forms.fail(sources,
                           tokens,
                           form,
                           std::format("unknown top-level LispB declaration '{}'", head));
            }
            auto name{forms.identifier(sources, tokens, forms.child(form, 1), "declaration name")};
            auto id{evaluator.bind(
                sources, tokens, forms, file, name, lispb::BindingKind::declaration, form)};
            owners.emplace(id, module);
            select(id);
        }
        auto start{static_cast<std::uint32_t>(exported.size())};
        for (auto form : export_names) {
            auto id{evaluator.lookup(file, forms.identifier(sources, tokens, form, "export name"))};
            if (!id) {
                forms.fail(sources, tokens, form, "cannot export an unbound name");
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

auto Compiler::analyze(Project const& project, ProjectModuleId const target) -> CompiledTarget& {
    reset_compilation();
    TemporaryStringScope temporary_strings{strings_};
    auto const output{project.output_path(target)};
    Evaluator evaluator;
    auto selected{evaluate_entry(sources_, tokens_, forms_, evaluator, project, target)};
    SchemaAnalyzer schemas;
    for (auto declaration : selected.registry) {
        auto form{evaluator.binding(declaration.binding).form};
        auto [name, type]{schemas.analyze_type_definition(
            sources_, tokens_, forms_, evaluator, form, manifest_.types)};
        if (!manifest_.types.bind(name, type)) {
            forms_.fail(sources_, tokens_, form, "duplicate registry type");
        }
    }
    for (auto declaration : selected.declarations) {
        auto form{evaluator.binding(declaration.binding).form};
        auto head{forms_.head(strings_, tokens_, form)};
        if (forms_.head_keyword(tokens_, form) == LanguageKeyword::type) {
            if (!std::ranges::contains(
                    selected.registry, declaration.binding, &SelectedDeclaration::binding)) {
                schemas.analyze_type_definition(
                    sources_, tokens_, forms_, evaluator, form, manifest_.types);
            }
            continue;
        }
        auto owner{std::format("{} {}",
                               project.module_name(declaration.module),
                               strings_.view(evaluator.binding(declaration.binding).name))};
        auto const kind{forms_.head_keyword(tokens_, form)};
        if (!kind) {
            forms_.fail(sources_,
                        tokens_,
                        form,
                        std::format("unknown top-level LispB declaration '{}'", head));
        }
        if (*kind != LanguageKeyword::schema_module && *kind != LanguageKeyword::settings_module) {
            forms_.fail(sources_, tokens_, form, "expected a top-level declaration");
        }
        module_owners_.push_back(std::move(owner));
        manifest_.modules.push_back(
            schemas.analyze_module(sources_, tokens_, forms_, evaluator, declarations_, form));
    }

    if (!manifest_.modules.empty()) {
        types_ = schema::resolve_type_graph(manifest_);
    }

    output_.publication = {.path_base = project.root,
                           .output_root = output,
                           .entry = std::string{project.module_name(target)}};
    for (std::uint32_t index{}; index < project.module_count(); ++index) {
        auto const module{ProjectModuleId{index}};
        output_.publication.entry_registries.emplace(
            project.module_name(module), project.strings().view(project.registry(module)));
        auto root{project.output_path(module)};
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
    TemporaryStringScope temporary_strings{strings_};
    ir_.clear();
    files_.clear();
    lowered_.clear();
    auto const count{manifest_.modules.size()};
    for (std::size_t owner{}; owner < count; ++owner) {
        auto const module{manifest_.modules[owner]};
        auto const first{files_.size()};
        files_.append_range(lispb::cpp::schema_files(
            ir_, lispb::cpp::lower_schema_module(ir_, manifest_, types_, module)));
        for (auto index{first}; index < files_.size(); ++index) {
            lowered_.push_back({index, owner});
        }
    }
    stage_ = Stage::lowered;
}

auto Compiler::generate(Project const& project, ProjectModuleId target) -> CompiledTarget& {
    if (stage_ != Stage::lowered) {
        throw std::logic_error{"Generation requires a successfully lowered entry"};
    }
    TemporaryStringScope temporary_strings{strings_};
    auto rendered{lispb::cpp::render_files(ir_, files_)};
    lispb::cpp::format_files(rendered, output_.publication.path_base);
    Compilation compilation;
    for (auto const& artifact : lowered_) {
        auto& file{rendered[artifact.index]};
        compilation.add_text(std::move(file.path), std::move(file.content));
        compilation.owners.push_back(module_owners_[artifact.declaration]);
    }
    auto const& schemas{manifest_.declarations.normal_modules};
    auto const count{manifest_.modules.size()};
    for (std::size_t owner{}; owner < count; ++owner) {
        auto const module{manifest_.modules[owner]};
        if (module.kind() == LanguageKeyword::schema_module &&
            schemas.s7_constructors[schemas.index(module)]) {
            auto const settings{schemas.settings[schemas.index(module)]};
            auto const path{manifest_.declarations.module_settings_store.header[settings]};
            compilation.add_text(strings_.view(path), cpp::scheme_constructors(types_));
            compilation.owners.push_back(module_owners_[owner]);
        }
    }

    generate_documentation(compilation, project, target, types_);
    output_.compilation = std::move(compilation);
    return output_;
}

auto Compiler::compile(Project const& project, ProjectModuleId target) -> CompiledTarget& {
    analyze(project, target);
    lower();
    return generate(project, target);
}

} // namespace lispb
