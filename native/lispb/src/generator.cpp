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
    auto linked_tables(detail::LoweringContext& ctx, LinkedTables const& links)
        -> detail::DeclarationEmission {
        auto const key{ctx.resolve(links.key)};
        auto const ops{intern_type("Links")};
        auto const kind{nested_type(ops, "Kind")};
        auto const prefix{
            [](LinkedCategory const& c) { return snake_case_type_name(c.name, false); }};
        auto const column{[&](std::string const& table, std::string const& field) {
            return member_call(member_call(named(table), "view"), field);
        }};
        auto const ids{named("ids")};
        auto const id_span{
            template_type(intern_type("std::span"), {decorate_type(key, "", " const")})};
        auto header{node_list()};
        header.add(line_comment(std::format("Linked by {}: category {}(), slot {}()",
                                            type_spelling(key),
                                            links.category,
                                            links.index)),
                   1);
        auto members{node_list()};
        members.add(using_declaration(store_text("Links"),
                                      template_type(named_type("ioj::RowLinks"),
                                                    {type_reference(key),
                                                     address_of(scope_name(key, links.category)),
                                                     address_of(scope_name(key, links.index))})),
                    2);
        FunctionDefinition ctor{.name = name(links.name),
                                .kind = FunctionKind::explicit_constructor,
                                .parameters = {parameter("std::pmr::memory_resource&", "memory")},
                                .implementation = {.kind = FunctionImplementationKind::body},
                                .flags = FunctionDefinition::header_definition};
        auto fields{node_list()};
        auto field = [&](CppTypeId type, std::string const& label) {
            fields.add(instance_member(type, store_text(label)), 1);
            ctor.implementation.initializers.push_back(
                member_initializer(store_text(label), named("memory")));
        };
        for (auto const& t : links.tables) {
            std::string categories;
            for (auto const& c : links.categories) {
                for (auto i : c.tables) {
                    if (&links.tables[i] == &t) {
                        categories += (categories.empty() ? "" : ", ") + c.name;
                    }
                }
            }
            using enum LinkedTable::Layout;
            auto const policy{t.layout == Dense      ? "dense"
                              : t.layout == External ? "external"
                              : t.layout == Blocked  ? "blocked"
                                                     : "indexed"};
            auto const type{ctx.resolve(t.type)};
            header.add(line_comment(std::format(
                           "{} ({} {}): {}", t.name, type_spelling(type), policy, categories)),
                       1);
            if (t.layout == Dense) {
                field(type, t.name);
            } else if (t.layout != External) {
                field(template_type(named_type("ioj::RowBlocks"), {type, kind}), t.name);
            }
        }
        for (auto const& c : links.categories) {
            field(intern_type(c.name + "Lookup"), prefix(c) + "_lookup");
        }
        members.add(header_function(add_function(ctor)), 2);
        for (auto const& c : links.categories) {
            auto const lookup{prefix(c) + "_lookup"};
            auto const category{scope_member(kind, c.name)};
            auto const result{c.name + "Insertion"};
            auto ranges{node_list()};
            auto insert{node_list()};
            auto retire{node_list()};
            insert.add(variable("auto const",
                                "count",
                                call(scope_name(ops, "insert"), {ids, category, named(lookup)})),
                       1);
            std::vector<Syntax> values;
            std::vector<std::size_t> dense;
            std::vector<FunctionParameterId> insertion_params{parameter(id_span, "ids")};
            std::vector<FunctionParameterId> params;
            for (auto i : c.tables) {
                auto const& t{links.tables[i]};
                using enum LinkedTable::Layout;
                auto const owner{named(t.name)};
                if (t.layout == External) {
                    auto const param{
                        parameter(decorate_type(ctx.resolve(t.type), "", "&"), t.name)};
                    insertion_params.push_back(param);
                    params.push_back(param);
                } else {
                    auto const range{"new_" + t.name};
                    ranges.add(instance_member(nested_type(ctx.resolve(t.type), "CompactView"),
                                               store_text(t.name)),
                               1);
                    auto const append{
                        t.layout == Dense
                            ? call(scope_name(ops, "append"), {owner, named("count")})
                            : member_call(owner, "append", {category, named("count")})};
                    insert.add(variable("auto const", range, append), 1);
                    values.push_back(named(range));
                }
                if (t.layout != Indexed) {
                    auto const reverse{
                        t.layout == Blocked
                            ? member_call(member_call(owner, "view", {category}), t.reverse)
                            : column(t.name, t.reverse)};
                    insert.add(expr_stmt(call(scope_name(ops, "link"),
                                              {ids, column(lookup, t.name), reverse})),
                               1);
                    dense.push_back(i);
                }
            }
            if (dense.empty()) {
                auto const keys{column(lookup, "keys")};
                insert.add(expr_stmt(call(scope_name(ops, "index_keys"), {ids, keys})), 1);
                params.push_back(parameter(id_span, "ids"));
                retire.add(expr_stmt(call(scope_name(ops, "retire_keys"), {ids, category, keys})));
            } else {
                params.push_back(parameter("std::span<std::uint32_t const>", "rows"));
                if (dense.size() > 1) {
                    params.push_back(parameter("std::pmr::memory_resource&", "scratch"));
                }
                auto const& primary{links.tables[dense.front()]};
                auto const keys{column(primary.name, primary.reverse)};
                for (auto i : dense | std::views::reverse) {
                    auto const& t{links.tables[i]};
                    std::vector<Syntax> columns;
                    for (auto const& other : links.categories) {
                        if (std::ranges::find(other.tables, i) != other.tables.end()) {
                            columns.push_back(
                                init_list({scope_member(kind, other.name),
                                           column(prefix(other) + "_lookup", t.name)}));
                        }
                    }
                    auto const rows{named("rows")};
                    auto const slots{column(lookup, t.name)};
                    if (t.layout == LinkedTable::Layout::Blocked) {
                        auto const reverse{
                            member_call(member_call(named(t.name), "view", {category}), t.reverse)};
                        retire.add(expr_stmt(call(scope_name(ops, "retire_block"),
                                                  {named(t.name),
                                                   category,
                                                   reverse,
                                                   keys,
                                                   rows,
                                                   slots,
                                                   named("scratch")})),
                                   1);
                    } else if (i == dense.front()) {
                        retire.add(
                            expr_stmt(call(
                                scope_name(ops, "retire"),
                                {named(t.name), keys, rows, category, slots, init_list(columns)})),
                            1);
                    } else {
                        retire.add(expr_stmt(call(scope_name(ops, "retire_linked"),
                                                  {named(t.name),
                                                   column(t.name, t.reverse),
                                                   keys,
                                                   rows,
                                                   slots,
                                                   init_list(columns),
                                                   named("scratch")})),
                                   1);
                    }
                }
            }
            insert.add(return_stmt(init_list(values)));
            members.add(add_record({.name = name(result), .children = ranges.build()}), 1);
            members.add(header_function(add_function(
                            {.name = name("insert_" + prefix(c) + "s"),
                             .return_type = intern_type(result),
                             .parameters = insertion_params,
                             .implementation = {.kind = FunctionImplementationKind::body,
                                                .body = insert.build()},
                             .flags = FunctionDefinition::header_definition})),
                        1);
            members.add(header_function(add_function(
                            {.name = name("retire_" + prefix(c) + "s"),
                             .return_type = intern_type("void"),
                             .parameters = params,
                             .implementation = {.kind = FunctionImplementationKind::body,
                                                .body = retire.build()},
                             .flags = FunctionDefinition::header_definition})),
                        2);
        }
        members.append(fields.build());
        header.add(add_record({.name = name(links.name), .children = members.build()}));
        return {.header = header.build(), .format_generated = true};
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
                emissions.push_back(emitter.linked_tables(ctx, links));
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
