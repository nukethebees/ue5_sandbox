#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "record_reader_lowering.h"
#include "record_writer_lowering.h"

#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir_builder.h>
#include <codegen/ast/include_style.h>
#include <codegen/ast/modules.h>
#include <codegen/ast/node_list_builder.h>
#include <codegen/ast/nodes.h>
#include <codegen/schema/declarations.h>
#include <codegen/schema/module_settings_store.h>
#include <lispb/indices.h>
#include <lispb/strings.h>

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lispb::codegen::detail {
namespace {

class ModuleAssembler : public CppIRBuilder {
  public:
    explicit ModuleAssembler(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto assemble_module(LoweringContext& ctx,
                         ModuleSettingsId settings,
                         std::span<DeclarationEmission> emissions) -> std::vector<ModuleId> {
        auto const& settings_store{ctx.declarations.module_settings_store};
        auto const has_output{
            std::ranges::any_of(emissions, [](DeclarationEmission const& emission) {
                return !emission.header.empty() || !emission.header_prefix.empty() ||
                       !emission.header_immediate_global.empty() ||
                       !emission.header_global.empty() || !emission.source.empty() ||
                       !emission.reader_declarations.empty() ||
                       !emission.writer_declarations.empty();
            })};
        if (!has_output) {
            return {};
        }

        auto header{node_list()};
        auto source{node_list()};
        header.add(include_dependencies(), 2);
        if (!settings_store.prelude_lines[settings].empty()) {
            header.add(raw_lines(ctx.declarations.items(settings_store.prelude_lines[settings])),
                       2);
        }
        if (settings_store.source[settings].has_value()) {
            source.add(include(store_text(source_include(ctx, settings)), IncludeStyle::quoted), 2);
            source.add(include_dependencies(), 2);
        }

        std::vector<ModuleId> additional;
        bool format_generated{};
        auto header_declarations{node_list()};
        auto header_sections{node_list()};
        auto source_definitions{node_list()};
        auto header_global{node_list()};
        auto reader_declarations{node_list()};
        std::vector<StringId> reader_includes;
        auto writer_declarations{node_list()};
        std::vector<StringId> writer_includes;
        bool has_header{};
        auto flush_header_declarations = [&] {
            if (!has_header) {
                return;
            }
            auto nodes{header_declarations.build()};
            if (auto const namespace_name{settings_store.namespace_name[settings]}) {
                header_sections.add(namespace_node(*namespace_name, nodes));
            } else {
                header_sections.append(nodes);
            }
            has_header = false;
        };
        bool has_source{};
        bool has_header_global{};
        for (auto& emission : emissions) {
            if (!emission.writer_declarations.empty()) {
                writer_declarations.append(std::move(emission.writer_declarations)).new_lines(2);
                for (auto const include_value : emission.writer_includes) {
                    if (std::ranges::find(writer_includes, include_value) ==
                        writer_includes.end()) {
                        writer_includes.push_back(include_value);
                    }
                }
            }
            if (!emission.reader_declarations.empty()) {
                reader_declarations.append(std::move(emission.reader_declarations)).new_lines(2);
                for (auto const include_value : emission.reader_includes) {
                    if (std::ranges::find(reader_includes, include_value) ==
                        reader_includes.end()) {
                        reader_includes.push_back(include_value);
                    }
                }
            }
            header.append(std::move(emission.header_prefix));
            if (!emission.header.empty()) {
                if (has_header) {
                    header_declarations.new_lines(2);
                }
                header_declarations.append(std::move(emission.header));
                has_header = true;
            }
            if (!emission.header_immediate_global.empty()) {
                flush_header_declarations();
                header_sections.new_lines(2).append(emission.header_immediate_global).new_lines(2);
            }
            if (!emission.header_global.empty()) {
                if (has_header_global) {
                    header_global.new_lines(2);
                }
                header_global.append(std::move(emission.header_global));
                has_header_global = true;
            }
            if (!emission.source.empty()) {
                if (has_source) {
                    source_definitions.new_lines(2);
                }
                source_definitions.append(std::move(emission.source));
                has_source = true;
            }
            format_generated = format_generated || emission.format_generated;
        }
        flush_header_declarations();
        auto source_nodes{source_definitions.build()};
        header.append(header_sections.build());
        header.append(header_global.build());
        if (settings_store.namespace_name[settings]) {
            if (!source_nodes.empty()) {
                source.add(namespace_node(*settings_store.namespace_name[settings],
                                          std::move(source_nodes)));
            }
        } else {
            source.append(std::move(source_nodes));
        }
        auto const header_file{add_file({.path = settings_store.header[settings],
                                         .nodes = header.build(),
                                         .flags = {.clang_format_off = !format_generated,
                                                   .format_generated = format_generated}})};
        CppFileId source_file;
        if (auto const path{settings_store.source[settings]}; path) {
            source_file = add_file({.path = *path,
                                    .nodes = source.build(),
                                    .flags = {.pragma_once = false,
                                              .clang_format_off = !format_generated,
                                              .format_generated = format_generated}});
        }
        auto const result{append_module(settings_store.name[settings], header_file, source_file)};

        auto reader_nodes{reader_declarations.build()};
        if (!reader_nodes.empty()) {
            auto reader{node_list()};
            reader.add(include(store_text(source_include(ctx, settings)), IncludeStyle::quoted));
            reader.add(include(store_text("ioj/s7/field_reader.h"), IncludeStyle::system));
            reader.add(include_dependencies());
            for (auto const include_value : reader_includes) {
                reader.add(include(include_value, IncludeStyle::quoted));
            }
            reader.new_lines(2);
            reader.add(namespace_node(store_text("ioj::s7"), reader_nodes));
            auto const reader_path{reader_header_path(ctx.text(settings_store.header[settings]))};
            auto const file{add_file({.path = store_text(reader_path),
                                      .nodes = reader.build(),
                                      .flags = {.format_generated = true}})};
            additional.push_back(append_module(
                store_text(ctx.text(settings_store.name[settings]) + "Reader"), file, {}));
        }

        auto writer_nodes{writer_declarations.build()};
        if (!writer_nodes.empty()) {
            auto writer{node_list()};
            writer.add(include(store_text(source_include(ctx, settings)), IncludeStyle::quoted));
            writer.add(include(store_text("ioj/s7/writer.h"), IncludeStyle::system));
            writer.add(include_dependencies());
            for (auto const include_value : writer_includes) {
                writer.add(include(include_value, IncludeStyle::quoted));
            }
            writer.new_lines(2);
            writer.add(namespace_node(store_text("ioj::s7"), writer_nodes));
            auto const path{writer_header_path(ctx.text(settings_store.header[settings]))};
            auto const file{add_file({.path = store_text(path),
                                      .nodes = writer.build(),
                                      .flags = {.format_generated = true}})};
            additional.push_back(append_module(
                store_text(ctx.text(settings_store.name[settings]) + "Writer"), file, {}));
        }

        std::vector<ModuleId> modules;
        modules.reserve(additional.size() + 1);
        modules.push_back(result);
        modules.insert(modules.end(), additional.begin(), additional.end());
        return modules;
    }
};

} // namespace

auto assemble_module(LoweringContext& ctx,
                     ModuleSettingsId settings,
                     std::span<DeclarationEmission> emissions) -> std::vector<ModuleId> {
    return ModuleAssembler{ctx.ir}.assemble_module(ctx, settings, emissions);
}

} // namespace lispb::codegen::detail
