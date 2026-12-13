#include <lispb/generator.h>

#include "declaration_emission.h"
#include "format_generated.h"
#include "lowering.h"
#include "lowering_context.h"
#include "record_reader_lowering.h"

#include <lispb/compilation.h>
#include <lispb/compiler_storage.h>
#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_file_flags.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/modules.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/generated_file.h>
#include <lispb/indices.h>
#include <lispb/path_utils.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/fixed_point_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/integer_varint_schemas.h>
#include <lispb/schema/declarations/linear_quantized_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/mini_float_schemas.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/optional_presence_bit_schemas.h>
#include <lispb/schema/declarations/optional_sentinel_schemas.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/declarations/umbrella_module_schemas.h>
#include <lispb/schema/declarations/union_schemas.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/facade_types.h>
#include <lispb/schema/fixed_point_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/integer_varint_types.h>
#include <lispb/schema/linear_quantized_types.h>
#include <lispb/schema/mini_float_types.h>
#include <lispb/schema/optional_presence_bit_types.h>
#include <lispb/schema/optional_sentinel_types.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/schema/union_types.h>
#include <lispb/strings.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

template <typename>
inline constexpr bool unlowered_declaration_schema{false};

auto declaration_emission_order(Declarations const& store,
                                ModuleHandle module,
                                std::span<DeclarationHandle const> declarations,
                                schema::TypeGraph const& graph,
                                lispb::detail::CompleteDependencies const& complete)
    -> std::vector<std::size_t> {
    std::map<DeclarationHandle, std::size_t> indices;
    auto const count{declarations.size()};
    for (std::size_t index{}; index < count; ++index) {
        indices.emplace(declarations[index], index);
    }
    std::vector<std::size_t> order;
    std::vector<bool> emitted(count);
    order.reserve(count);
    auto visit = [&](auto&& self, std::size_t index) -> void {
        if (emitted[index]) {
            return;
        }
        emitted[index] = true;
        auto const type{graph.find_declared(module, declaration_name(store, declarations[index]))};
        if (type) {
            for (auto const dependency : graph.dependencies_of(*type)) {
                auto const node{dependency};
                auto const found{indices.find(graph.source_declaration(node))};
                if (graph.module(node) != module || found == indices.end()) {
                    continue;
                }
                self(self, found->second);
            }
            for (auto const dependency : complete.of(*type)) {
                auto const node{dependency};
                auto const found{indices.find(graph.source_declaration(node))};
                if (graph.module(node) == module && found != indices.end()) {
                    self(self, found->second);
                }
            }
        }
        order.push_back(index);
    };
    for (std::size_t index{}; index < count; ++index) {
        visit(visit, index);
    }
    return order;
}

class ModuleLowering : public CppIRBuilder {
  public:
    explicit ModuleLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Module emission
    /* **************************************** */
    auto linked_tables(LinkedTables const& links) -> detail::DeclarationEmission {
        std::string code{"struct " + links.name + " {\n"};
        auto const& key{links.key};
        auto const kind{"id." + links.category + "()"};
        auto const slot{"id." + links.index + "()"};
        std::string init;
        auto const field{[&](std::string const& type, std::string const& name) {
            code += type + " " + name + ";\n";
            init += (init.empty() ? " : " : ", ") + name + "{memory}";
        }};
        for (auto const& t : links.tables) {
            if (t.layout == LinkedTable::Layout::Dense) {
                field("ioj::DenseRows<" + key + ", " + t.type + ">", t.name);
            }
        }
        for (auto const& c : links.categories) {
            auto const entry{c.name + "LookupEntry"};
            code += "struct " + entry + " { std::uint8_t live{};\n";
            for (auto i : c.tables) {
                auto const& t{links.tables[i]};
                if (t.layout == LinkedTable::Layout::Dense) {
                    code += "std::uint32_t " + t.name + "{};\n";
                }
            }
            code += "};\n";
            auto const prefix{snake_case_type_name(c.name, false) + "_"};
            field("ioj::IndexedRows<" + entry + ">", prefix + "lookup");
            for (auto i : c.tables) {
                auto const& t{links.tables[i]};
                if (t.layout == LinkedTable::Layout::Indexed) {
                    field(t.type, prefix + t.name);
                }
            }
        }
        code += "explicit " + links.name + "(std::pmr::memory_resource& memory)" + init + " {}\n";
        for (auto const& t : links.tables) {
            if (t.layout != LinkedTable::Layout::Dense) {
                continue;
            }
            code += "void repair_" + t.name + "(" + key + " id, std::uint32_t row) {switch(" +
                    kind + ") {\n";
            for (auto const& c : links.categories) {
                for (auto i : c.tables) {
                    if (&links.tables[i] == &t) {
                        code += "case decltype(" + kind + ")::" + c.name + ": " +
                                snake_case_type_name(c.name, false) + "_lookup.rows[" + slot +
                                "]." + t.name + "=row; return;\n";
                    }
                }
            }
            code += "default: std::unreachable();}}\n";
        }
        for (auto op : {std::string_view{"insert"}, std::string_view{"retire"}}) {
            code += "void " + std::string{op} + "(std::span<" + key + " const> ids" +
                    (op == "retire" ? ", std::span<std::uint32_t const> rows) {for(auto "
                                      "row:rows){auto const id{ids[row]};"
                                    : ") {for(auto const id: ids){") +
                    "switch(" + kind + ") {\n";
            for (auto const& c : links.categories) {
                auto const prefix{snake_case_type_name(c.name, false) + "_"};
                code += "case decltype(" + kind + ")::" + c.name + ": {auto& entry=" + prefix +
                        "lookup.";
                code += op == "insert" ? "append(" + slot + "); entry.live=1;"
                                       : "rows[" + slot + "]; assert(entry.live);";
                for (auto i : c.tables) {
                    auto const& t{links.tables[i]};
                    auto const& n{t.name};
                    if (t.layout == LinkedTable::Layout::Indexed) {
                        if (op == "insert") {
                            code += prefix + n + ".set_num(" + slot + "+1);";
                        }
                    } else if (op == "insert") {
                        code += "entry." + n + "=" + n + ".append(id);";
                    } else {
                        code += n + ".erase(entry." + n + ",[this](auto moved,auto row){repair_" +
                                n + "(moved,row);});";
                    }
                }
                if (op == "retire") {
                    code += "entry={};";
                }
                code += "break;}\n";
            }
            code += "default: std::unreachable();}}}\n";
        }
        code += "};";
        auto header{node_list()};
        header.add(raw(code));
        detail::DeclarationEmission result;
        result.header = header.build();
        result.format_generated = true;
        return result;
    }

    auto generated_forward_declarations(ModuleHandle module, schema::TypeGraph const& graph)
        -> detail::DeclarationEmission {
        std::set<schema::TypeId> targets;
        for (auto const use : graph.type_uses()) {
            auto const signature{lispb::detail::is_record_signature(use, graph)};
            if (graph.module(use) == module &&
                uses_forward_declaration(graph.target(use),
                                         graph,
                                         signature ? graph.kind(use)
                                                   : TypeReferenceKind::ordinary) &&
                (graph.module(
                     graph.occurrences().type[graph.occurrences().index(graph.target(use))]) ==
                     module ||
                 (signature && uses_cross_module_signature_forward_declaration(
                                   graph.target(use), graph.kind(use), graph)))) {
                targets.insert(
                    graph.occurrences().type[graph.occurrences().index(graph.target(use))]);
            }
        }
        auto decls{node_list()};
        auto prefix{node_list()};
        for (auto const target : targets) {
            auto const node{target};
            auto const namespace_name{std::string{text_view(graph.namespace_name(node))}};
            auto declaration{forward_declaration(
                store_text(std::string{
                    text_view(graph.cpp_spelling(node))
                        .substr(namespace_name.empty() ? 0 : namespace_name.size() + 2)}),
                *forward_declaration_kind(node, graph))};
            if (graph.module(node) == module) {
                decls.add(declaration);
            } else if (namespace_name.empty()) {
                prefix.add(declaration);
            } else {
                auto children{node_list()};
                children.add(declaration);
                prefix.add(namespace_node(store_text(namespace_name), children.build()));
            }
        }
        return {.header_prefix = prefix.build(), .header = decls.build()};
    }
    auto lower_s7_constructors(detail::LoweringContext& ctx) -> detail::DeclarationEmission {
        auto const& records{ctx.declarations.records};
        std::map<std::string, schema::TypeId> tags;
        std::set<std::string> functions{
            "copy-with", "record-ref", "record-set!", "deep-copy", "import", "export"};
        for (auto const type : ctx.semantic.types()) {
            auto const record{ctx.semantic.source_declaration(type)};
            if (!record.value || record.kind() != DeclarationKind::record ||
                !records.s7_tag[record]) {
                continue;
            }
            auto const tag{ctx.text(*records.s7_tag[record])};
            if (tag.empty() ||
                tag.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_?!") !=
                    std::string::npos ||
                (tag.front() >= '0' && tag.front() <= '9')) {
                throw std::invalid_argument{std::format("Invalid S7 constructor tag '{}'", tag)};
            }
            if (!tags.emplace(tag, type).second) {
                throw std::invalid_argument{std::format("Duplicate S7 record tag '{}'", tag)};
            }
            if (records.s7_constructor[record]) {
                if (!functions.insert(tag).second) {
                    throw std::invalid_argument{
                        std::format("Duplicate S7 record function '{}'", tag)};
                }
            }
        }
        std::string source;
        auto const& members{ctx.declarations.child_occurrences};
        for (auto const& [tag, type] : tags) {
            auto const record{ctx.semantic.source_declaration(type)};
            std::string fields;
            std::string defaults;
            bool has_defaults{};
            for (auto const path :
                 schema::record_fields(ctx.semantic, ctx.semantic.module(type), record)) {
                auto const field{path.member};
                auto const& options{members.s7[field]};
                if (options.flags.exclude()) {
                    continue;
                }

                auto key{ctx.text(options.name.value ? options.name : members.name[field])};
                if (!options.name.value) {
                    std::ranges::replace(key, '_', '-');
                }
                std::format_to(std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", key);
                auto const value{options.default_expression};
                auto const& payloads{ctx.declarations.initializers};
                std::string expression;
                switch (value.kind) {
                    case InitializerKind::absent:
                        defaults += " #f";
                        continue;
                    case InitializerKind::target:
                        expression = ctx.text(payloads.texts[value.index]);
                        break;
                    case InitializerKind::integer:
                        expression = lispb::to_string(payloads.integers[value.index]);
                        break;
                    case InitializerKind::float32:
                        expression = std::format(
                            "{:.17e}", static_cast<double>(payloads.float32_values[value.index]));
                        break;
                    case InitializerKind::float64:
                        expression = std::format("{:.17e}", payloads.float64_values[value.index]);
                        break;
                    case InitializerKind::boolean:
                        expression = value.index != 0 ? "#t" : "#f";
                        break;
                    case InitializerKind::string:
                        expression = "\"";
                        for (auto const c : ctx.text(payloads.texts[value.index])) {
                            if (c == '"' || c == '\\') {
                                expression += '\\';
                            }
                            expression += c;
                        }
                        expression += '"';
                        break;
                }
                has_defaults = true;
                defaults += std::format(" (lambda () {})", expression);
            }
            auto const constructor{
                std::format("(ioj-constructor :{} #({}) {}{})",
                            tag,
                            fields,
                            records.s7_positional[record] ? "#t" : "#f",
                            has_defaults ? std::format(" (vector{})", defaults) : "")};
            source += records.s7_constructor[record]
                        ? std::format("(define {} {})\n", tag, constructor)
                        : constructor + "\n";
        }
        auto body{node_list()};
        body.add(return_stmt(ctx.ir.raw_string_literal(source)));
        FunctionDefinition const function{
            .name = this->name("s7_record_constructors"),
            .return_type = std_types().string_view,
            .return_syntax = ReturnSyntax::trailing,
            .implementation = {.kind = FunctionImplementationKind::body, .body = body.build()},
            .flags = FunctionDefinition::constexpr_header_definition};
        auto decls{node_list()};
        decls.add(header_function(add_function(function)));
        return {.header = decls.build()};
    }
    auto lower_umbrella(detail::LoweringContext& ctx, ModuleHandle module) -> ModuleId {
        auto const settings{ctx.declarations.umbrella_modules
                                .settings[ctx.declarations.umbrella_modules.index(module)]};
        auto nodes{node_list()};
        for (auto const header : ctx.declarations.items(
                 ctx.declarations.umbrella_modules
                     .headers[ctx.declarations.umbrella_modules.index(module)])) {
            nodes.add(include(header, IncludeStyle::quoted));
        }
        if (!ctx.declarations.module_settings_store
                 .prelude_lines[ctx.declarations.module_settings_store.index(settings)]
                 .empty()) {
            std::string prelude;
            for (auto const line : ctx.declarations.items(
                     ctx.declarations.module_settings_store
                         .prelude_lines[ctx.declarations.module_settings_store.index(settings)])) {
                if (!prelude.empty()) {
                    prelude += '\n';
                }
                prelude += ctx.declarations.strings().view(line);
            }
            nodes.new_lines(2).add(raw(prelude));
        }
        auto const& settings_store{ctx.declarations.module_settings_store};
        auto const row{settings_store.index(settings)};
        CppFileFlags file_flags;
        file_flags.set_clang_format_off(true);
        auto const file{add_file(
            {.path = settings_store.header[row], .nodes = nodes.build(), .flags = file_flags})};
        return append_module(settings_store.name[row], file);
    }
};

} // namespace

auto lower_schema_module(CppIR& ir,
                         Manifest& manifest,
                         schema::TypeGraph const& graph,
                         ModuleHandle module_id) -> std::vector<ModuleId> {
    ModuleLowering emitter{ir};
    auto const& complete{graph.complete_dependencies()};
    auto& store{manifest.declarations};
    std::vector<ModuleId> result;
    detail::LoweringContext ctx{ir, store, manifest.types, graph, module_id};
    auto const module{module_id};
    switch (module.kind()) {
        case lispb::ModuleKind::normal: {

            auto const settings{store.normal_modules.settings[store.normal_modules.index(module)]};
            auto const decls{store.expanded_declarations(module)};
            std::vector<detail::DeclarationEmission> emissions;
            emissions.reserve(decls.size() + 1);
            emissions.push_back(emitter.generated_forward_declarations(module_id, graph));
            for (auto const index :
                 declaration_emission_order(store, module_id, decls, graph, complete)) {
                auto const declaration{decls[index]};
                emissions.push_back([&]() -> detail::DeclarationEmission {
                    auto const value{declaration};
                    auto const lower_projected_packed =
                        [&](auto const& columns) -> detail::DeclarationEmission {
                        if (!columns.cpp_projection[value]) {
                            return {};
                        }
                        return detail::lower_packed_value(
                            ctx, value, *graph.find_declared(module_id, columns.name[value]));
                    };
                    switch (value.kind()) {
                        case DeclarationKind::integer_scalar:
                            return lower_projected_packed(store.integer_scalars);
                        case DeclarationKind::record: {
                            if (!store.records.cpp_projection[value]) {
                                return {};
                            }
                            if (store.records.layout[value] == LayoutKind::packed) {
                                auto result{detail::lower_packed_value(
                                    ctx,
                                    value,
                                    *graph.find_declared(module_id, store.records.name[value]))};
                                if (store.records.s7_tag[value]) {
                                    detail::lower_record_codecs(ctx, value, result);
                                }
                                return result;
                            }
                            return detail::lower_record(ctx, value);
                        }
                        case DeclarationKind::tagged_union:
                            return lower_projected_packed(store.tagged_unions);
                        case DeclarationKind::union_type: {
                            if (!store.unions.cpp_projection[value]) {
                                return {};
                            }
                            if (store.unions.layout[value] == LayoutKind::packed) {
                                return detail::lower_packed_value(
                                    ctx,
                                    value,
                                    *graph.find_declared(module_id, store.unions.name[value]));
                            }
                            return detail::lower_union(ctx, value);
                        }
                        case lispb::DeclarationKind::soa: {

                            return detail::lower_soa_declaration(ctx, value);
                        }
                        case lispb::DeclarationKind::facade: {

                            return detail::lower_facade(ctx, value);
                        }
                        case lispb::DeclarationKind::enumeration: {
                            return detail::lower_enum(ctx, value, settings);
                        }
                        case DeclarationKind::fixed_point:
                            return lower_projected_packed(store.fixed_points);
                        case DeclarationKind::linear_quantized:
                            return lower_projected_packed(store.linear_quantizeds);
                        case DeclarationKind::mini_float:
                            return lower_projected_packed(store.mini_floats);
                        case DeclarationKind::optional_presence_bit:
                            return lower_projected_packed(store.optional_presence_bits);
                        case DeclarationKind::optional_sentinel:
                            return lower_projected_packed(store.optional_sentinels);
                        case DeclarationKind::integer_varint:
                            return {};
                        default:
                            std::unreachable();
                    }
                }());
            }
            auto const& links{store.normal_modules.links[module]};
            if (!links.name.empty()) {
                emissions.push_back(emitter.linked_tables(links));
            }
            if (store.normal_modules.s7_constructors[store.normal_modules.index(module)]) {
                emissions.push_back(emitter.lower_s7_constructors(ctx));
            }
            auto lowered{detail::assemble_module(ctx, settings, emissions)};
            result.insert(result.end(),
                          std::make_move_iterator(lowered.begin()),
                          std::make_move_iterator(lowered.end()));
            break;
        }
        case lispb::ModuleKind::settings: {

            auto lowered{detail::lower_settings_module(ctx, module)};
            result.insert(result.end(),
                          std::make_move_iterator(lowered.begin()),
                          std::make_move_iterator(lowered.end()));
            break;
        }
        case lispb::ModuleKind::umbrella: {

            result.push_back(emitter.lower_umbrella(ctx, module));
            break;
        }
        default:
            std::unreachable();
    }
    return result;
}

auto lower_modules(CppIR& ir, Manifest& manifest, schema::TypeGraph const& graph)
    -> std::vector<ModuleId> {
    std::vector<ModuleId> result;
    for (auto module : manifest.modules) {
        result.append_range(lower_schema_module(ir, manifest, graph, module));
    }
    return result;
}

auto schema_files(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<CppFileId> {
    std::vector<CppFileId> result;
    for (auto const module : modules) {
        auto const row{ir.modules.index(module)};
        for (auto const file : {ir.modules.header[row], ir.modules.source[row]}) {
            if (file.value) {
                auto& flags{ir.files.flags[ir.files.index(file)]};
                flags.set_clang_format_off(false);
                flags.set_format_generated(true);
                result.push_back(file);
            }
        }
    }
    return result;
}

auto render_files(CppIR& ir, std::span<CppFileId const> files) -> std::vector<GeneratedFile> {
    std::vector<GeneratedFile> result;
    std::set<std::string> paths;
    result.reserve(files.size());
    CppRenderer renderer{ir};
    for (auto const file : files) {
        auto const row{ir.files.index(file)};
        auto path{std::filesystem::path{ir.strings.view(ir.files.path[row])}.lexically_normal()};
        if (!paths.insert(output_path_key(path)).second) {
            throw std::invalid_argument{
                std::format("Duplicate generated output path: {}", path.string())};
        }
        ir.merge_adjacent_namespaces(file);
        result.push_back(
            {std::move(path), renderer.render(file), ir.files.flags[row].format_generated()});
    }
    return result;
}

void format_files(std::span<GeneratedFile> files, std::filesystem::path const& project_root) {
    std::vector<detail::FormatInput> inputs;
    std::vector<GeneratedFile*> selected;
    for (auto& file : files) {
        if (file.format_generated) {
            inputs.push_back({file.content, project_root / file.path});
            selected.push_back(&file);
        }
    }
    auto formatted{detail::format_generated(inputs)};
    auto const count{selected.size()};
    for (std::size_t index{}; index < count; ++index) {
        selected[index]->content = std::move(formatted[index]);
    }
}

auto render_modules(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<GeneratedFile> {
    return render_files(ir, schema_files(ir, modules));
}

} // namespace lispb::cpp
