#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"

#include <codegen/ast/access.h>
#include <codegen/ast/cpp_file_definition.h>
#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir_builder.h>
#include <codegen/ast/cpp_types.h>
#include <codegen/ast/expr.h>
#include <codegen/ast/function_body_layout.h>
#include <codegen/ast/function_definition.h>
#include <codegen/ast/function_receiver.h>
#include <codegen/ast/include_style.h>
#include <codegen/ast/indices.h>
#include <codegen/ast/modules.h>
#include <codegen/ast/node_id.h>
#include <codegen/ast/node_list_builder.h>
#include <codegen/ast/nodes.h>
#include <codegen/ast/record_kind.h>
#include <codegen/ast/return_syntax.h>
#include <codegen/ast/unary_operator.h>
#include <codegen/schema/declarations.h>
#include <codegen/schema/indices.h>
#include <codegen/schema/module_settings_store.h>
#include <codegen/schema/setting_apply_mode.h>
#include <codegen/schema/setting_category_schemas.h>
#include <codegen/schema/setting_control_kind.h>
#include <codegen/schema/setting_control_schemas.h>
#include <codegen/schema/setting_device.h>
#include <codegen/schema/setting_schemas.h>
#include <codegen/schema/settings_module_schemas.h>
#include <codegen/schema/type_refs.h>
#include <lispb/indices.h>
#include <lispb/strings.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::codegen::detail {
namespace {

class SettingsLowering : public CppIRBuilder {
    struct SettingsFunctions {
        std::array<FunctionId, 3> descriptors;
        FunctionId visitor;
        std::vector<FunctionId> setters;
    };

  public:
    explicit SettingsLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Lowering
    /* **************************************** */
    auto lower_settings_module(LoweringContext& ctx, ModuleHandle module) -> std::vector<ModuleId> {
        auto const& modules{ctx.declarations.settings_modules};
        auto const& setting_schemas{ctx.declarations.settings};
        auto const& settings_store{ctx.declarations.module_settings_store};
        auto const module_row{modules.index(module)};
        auto const settings{modules.settings[module_row]};
        auto const settings_row{settings_store.index(settings)};
        auto const setting_list{ctx.declarations.items(modules.settings_list[module_row])};
        std::vector<CppTypeId> setting_types;
        setting_types.reserve(setting_list.size());
        for (auto const setting : setting_list) {
            setting_types.push_back(
                ctx.resolve(setting_schemas.value_type[setting_schemas.index(setting)]));
        }
        auto const functions{build_functions(ctx, module, setting_types)};
        auto result{build_type_headers(ctx, module, setting_types)};
        auto const include_directory{
            std::filesystem::path{source_include(ctx, settings)}.parent_path()};
        auto header_nodes{node_list()};
        for (auto const type : {"GameSettingCategoryDescriptor", "GameSettingDescriptor"}) {
            auto const include_value{
                (include_directory / (snake_case_type_name(type) + ".h")).generic_string()};
            header_nodes.add(include(store_text(include_value), IncludeStyle::quoted), 1);
        }
        auto const storage_module{modules.storage_module[module_row]};
        auto const state_include{source_include(ctx, storage_module)};
        header_nodes.add(include(store_text(state_include), IncludeStyle::quoted), 1)
            .add(include_dependencies(), 2);
        auto const prelude{settings_store.prelude_lines[settings_row]};
        if (!prelude.empty()) {
            header_nodes.add(raw(join_lines(ctx, prelude)), 2);
        }
        auto declarations{node_list()};
        for (auto function_id : functions.descriptors) {
            declarations.add(declaration(function_id), 1);
        }
        declarations.add(header_function(functions.visitor), 2);
        for (auto const setter : functions.setters) {
            declarations.add(declaration(setter), 1);
        }
        if (auto const scope{settings_store.namespace_name[settings_row]}) {
            header_nodes.add(namespace_node(*scope, declarations.build()));
        } else {
            header_nodes.append(declarations.build());
        }
        auto const header_file{add_file({.path = settings_store.header[settings_row],
                                         .nodes = header_nodes.build(),
                                         .flags = CppFileDefinition::formatted_header})};
        CppFileId source_file;
        if (auto const path{settings_store.source[settings_row]}) {
            auto source_nodes{node_list()};
            source_nodes
                .add(include(store_text(source_include(ctx, settings)), IncludeStyle::quoted), 1)
                .add(include_dependencies(), 2)
                .append(build_source(ctx, module, functions));
            source_file = add_file({.path = *path,
                                    .nodes = source_nodes.build(),
                                    .flags = CppFileDefinition::formatted_source});
        }
        result.push_back(
            append_module(settings_store.name[settings_row], header_file, source_file));
        return result;
    }
  private:
    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto title_case(std::string const& value) -> std::string {
        std::string result{};
        bool capitalize{true};
        std::string token;
        auto flush_token = [&]() {
            if (token.empty()) {
                return;
            }
            if (token == "aa") {
                result += "AA";
            } else if (token == "vsync") {
                result += "VSync";
            } else if (token == "ui") {
                result += "UI";
            } else {
                token.front() =
                    static_cast<char>(std::toupper(static_cast<unsigned char>(token.front())));
                result += token;
            }
            token.clear();
            capitalize = true;
        };
        for (auto const character : value) {
            if (character == '_' || character == '-' || character == ':') {
                flush_token();
            } else {
                token += capitalize
                           ? static_cast<char>(std::tolower(static_cast<unsigned char>(character)))
                           : character;
                capitalize = false;
            }
        }
        flush_token();
        return result;
    }
    auto enum_name(SettingApplyMode const value) -> std::string_view {
        switch (value) {
            case SettingApplyMode::immediate:
                return "Immediate";
            case SettingApplyMode::deferred:
                return "Deferred";
            case SettingApplyMode::confirm:
                return "Confirm";
        }
        return "Deferred";
    }
    auto enum_name(SettingControlKind const value) -> std::string_view {
        switch (value) {
            case SettingControlKind::toggle:
                return "Toggle";
            case SettingControlKind::choice:
                return "Choice";
            case SettingControlKind::float_range:
                return "FloatRange";
            case SettingControlKind::integer_range:
                return "IntegerRange";
            case SettingControlKind::custom:
                return "Custom";
        }
        return "Custom";
    }
    auto enum_name(SettingDevice const value) -> std::string_view {
        switch (value) {
            case SettingDevice::shared:
                return "Shared";
            case SettingDevice::keyboard_mouse:
                return "KeyboardMouse";
            case SettingDevice::controller:
                return "Controller";
        }
        return "Shared";
    }
    auto setting_type_name(LoweringContext& ctx, SettingId const setting) -> std::string {
        auto const& decls{ctx.declarations};
        auto const type{decls.settings.value_type[setting]};
        auto const name{ctx.text(decls.type_refs.name[type])};
        return title_case(name.starts_with('@') ? name.substr(1) : name);
    }
    auto text_literal(std::string_view const value) -> Expr { return string_literal(value); }
    auto text_value(std::string_view const value) -> Expr { return string_literal(value); }
    auto read_setting(SettingSchemas const& settings, SettingId setting, Expr state) -> Expr {
        auto const group{member_access(state, settings.category[setting])};
        auto const name{settings.name[setting]};
        if (auto const storage{settings.packed_storage[setting]}) {
            return member_call(member_access(group, *storage), name);
        }
        return member_access(group, name);
    }
    auto build_functions(LoweringContext& ctx,
                         ModuleHandle const module,
                         std::span<CppTypeId const> const setting_types) -> SettingsFunctions {
        auto const& decls{ctx.declarations};
        auto const module_row{decls.settings_modules.index(module)};
        auto const state_name{ctx.text(decls.settings_modules.state_name[module_row])};
        auto const settings{decls.items(decls.settings_modules.settings_list[module_row])};
        auto const state{named("state")};
        auto const id{named("id")};
        auto const value{named("value")};
        auto const id_parameter{parameter("GameSetting const", "id")};
        auto create = [&](std::string_view name,
                          CppTypeId type,
                          std::vector<FunctionParameterId> parameters,
                          Nodes body) {
            return FunctionDefinition{.name = this->name(name),
                                      .return_type = type,
                                      .return_syntax = ReturnSyntax::trailing,
                                      .parameters = std::move(parameters),
                                      .implementation = {.kind = FunctionImplementationKind::body,
                                                         .body = std::move(body)},
                                      .export_specifier =
                                          decls.settings_modules.export_specifier[module_row]};
        };
        auto span_type = [&](std::string_view element) {
            return template_type(std_types().span,
                                 {decorate_type(named_type(element), "", " const")});
        };
        auto const categories{create("game_setting_category_descriptors",
                                     span_type("GameSettingCategoryDescriptor"),
                                     {},
                                     {return_stmt(named("category_descriptors"))})};
        auto const descriptors{create("game_setting_descriptors",
                                      span_type("GameSettingDescriptor"),
                                      {},
                                      {return_stmt(named("descriptors"))})};
        auto const descriptor{
            create("game_setting_descriptor",
                   decorate_type(named_type("GameSettingDescriptor"), "", " const&"),
                   {id_parameter},
                   {return_stmt(subscript(named("descriptors"),
                                          static_cast_expr(std_types().size_t, id)))})};

        std::vector<SwitchCaseId> visitor_cases;
        std::vector<CppTypeId> value_types;
        auto const setting_count{settings.size()};
        for (std::size_t index{}; index < setting_count; ++index) {
            auto const setting{settings[index]};
            auto const field{read_setting(decls.settings, setting, state)};
            auto const other_fields{read_setting(decls.settings, setting, named("other_states"))};
            auto const label{scope_member(named_type("GameSetting"),
                                          title_case(ctx.text(decls.settings.name[setting])))};
            visitor_cases.push_back(
                switch_case(label,
                            block({return_stmt(call(this->name("operation"),
                                                    {field, pack_expansion(other_fields)}))}),
                            false));

            auto const type{setting_types[index]};
            if (!std::ranges::contains(value_types, type_spelling_id(type), [this](auto t) {
                    return type_spelling_id(t);
                })) {
                value_types.push_back(type);
            }
        }
        FunctionDefinition const visitor{
            .name = this->name("visit_game_setting"),
            .return_type = intern_type("auto"),
            .parameters = {id_parameter,
                           parameter("auto", "operation"),
                           parameter(state_name + " const&", "state"),
                           parameter("auto const&...", "other_states")},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {switch_stmt(id, visitor_cases),
                                        assertion(literal(false)),
                                        expr_stmt(call(std_types().unreachable))}},
            .flags = FunctionDefinition::header_definition};

        SettingsFunctions result{
            add_functions(categories, descriptors, descriptor), add_function(visitor), {}};
        for (auto const type : value_types) {
            std::vector<SwitchCaseId> cases;
            for (std::size_t index{}; index < setting_count; ++index) {
                if (type_spelling_id(setting_types[index]) != type_spelling_id(type)) {
                    continue;
                }
                auto const setting{settings[index]};
                auto const name{decls.settings.name[setting]};
                auto const group{member_access(state, decls.settings.category[setting])};
                auto const storage{decls.settings.packed_storage[setting]};
                auto const write{storage ? expr_stmt(member_call(member_access(group, *storage),
                                                                 "set_" + ctx.text(name),
                                                                 {value}))
                                         : assignment(member_access(group, name), value)};
                cases.push_back(
                    switch_case(scope_member(named_type("GameSetting"), title_case(ctx.text(name))),
                                block({write, return_stmt(literal(true))}),
                                false));
            }
            cases.push_back(switch_case({}, block({return_stmt(literal(false))}), false));
            result.setters.push_back(add_function(create(
                "set_game_setting_value",
                std_types().bool_,
                {parameter(state_name + "&", "state"), id_parameter, parameter(type, "value")},
                {switch_stmt(id, cases)})));
        }
        return result;
    }
    auto settings_api(LoweringContext& ctx,
                      ModuleHandle module,
                      std::span<CppTypeId const> setting_types) -> NodeId {
        auto const& modules{ctx.declarations.settings_modules};
        auto const module_row{modules.index(module)};
        auto members{node_list()};
        members.add(access(Access::public_), 1);
        auto const settings{ctx.declarations.items(modules.settings_list[module_row])};
        auto const setting_count{settings.size()};
        for (std::size_t index{}; index < setting_count; ++index) {
            auto const setting{settings[index]};
            auto const name{ctx.declarations.settings.name[setting]};
            FunctionDefinition const getter{
                .name = this->name(name),
                .return_type = setting_types[index],
                .return_syntax = ReturnSyntax::trailing,
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {return_stmt(
                                       read_setting(ctx.declarations.settings,
                                                    setting,
                                                    member_call(call(this->name("derived")),
                                                                "settings_state")))}},
                .receiver = FunctionReceiver::const_,
                .flags = FunctionDefinition::header_definition};
            members.add(header_function(add_function(getter)), 2);

            FunctionDefinition const setter{
                .name = this->name("set_" + ctx.text(name)),
                .return_type = std_types().void_,
                .parameters = {parameter(decorate_type(setting_types[index], "", " const"),
                                         "value")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {expr_stmt(
                                       member_call(call(this->name("derived")),
                                                   "set_setting",
                                                   {scope_member(named_type("GameSetting"),
                                                                 title_case(ctx.text(name))),
                                                    named("value")}))}},
                .flags = FunctionDefinition::header_definition};
            members.add(header_function(add_function(setter)), 2);
        }
        members.add(access(Access::private_), 1);
        for (auto const is_const : {false, true}) {
            auto const derived_type{intern_type(is_const ? "Derived const&" : "Derived&")};
            FunctionDefinition const function{
                .name = this->name("derived"),
                .return_type = derived_type,
                .return_syntax = ReturnSyntax::trailing,
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {return_stmt(static_cast_expr(
                                       derived_type,
                                       unary(UnaryOperator::dereference, named("this"))))}},
                .receiver = is_const ? FunctionReceiver::const_ : FunctionReceiver::unqualified,
                .flags = FunctionDefinition::header_definition,
                .formatting = {.body_layout = FunctionBodyLayout::compact}};
            members.add(header_function(add_function(function)), 1);
        }
        auto const result{add_record({.name = this->name(modules.api_name[module_row]),
                                      .kind = RecordKind::class_,
                                      .children = members.build(),
                                      .template_declaration = template_declaration(
                                          {type_template_parameter(store_text("Derived"))})})};
        return result;
    }
    auto build_type_headers(LoweringContext& ctx,
                            ModuleHandle const module,
                            std::span<CppTypeId const> const setting_types)
        -> std::vector<ModuleId> {
        auto const& modules{ctx.declarations.settings_modules};
        auto const& setting_schemas{ctx.declarations.settings};
        auto const& controls{ctx.declarations.setting_controls};
        auto const& decls{ctx.declarations};
        auto const module_row{modules.index(module)};
        auto const settings{modules.settings[module_row]};
        auto const setting_list{decls.items(modules.settings_list[module_row])};
        std::vector<std::string> setting_names;
        std::vector<std::string> category_names;
        std::vector<CppTypeId> value_types;
        std::vector<std::string> type_names;
        auto payload_types{node_list()};
        auto const value_type_enum{named_type("GameSettingValueType")};
        auto const type_identity{named_type("std::type_identity",
                                            NameOrigin::global,
                                            {dependency("std::type_identity", "type_traits")})};
        std::vector<std::string> backends;
        std::vector<std::string> option_providers;
        std::vector<std::string> availability_providers;
        auto const setting_count{setting_list.size()};
        for (std::size_t index{}; index < setting_count; ++index) {
            auto const setting{setting_list[index]};
            auto const row{setting_schemas.index(setting)};
            auto const control_row{controls.index(setting_schemas.control[row])};
            auto const type{setting_types[index]};
            auto const type_name{setting_type_name(ctx, setting)};
            if (!std::ranges::contains(
                    value_types, type_spelling_id(type), [this](CppTypeId value) {
                        return type_spelling_id(value);
                    })) {
                value_types.push_back(type);
                FunctionDefinition const payload_type{
                    .name = this->name("game_setting_value_type"),
                    .return_type = value_type_enum,
                    .return_syntax = ReturnSyntax::trailing,
                    .parameters = {parameter(template_type(type_identity, {type}))},
                    .implementation = {.kind = FunctionImplementationKind::body,
                                       .body = {return_stmt(
                                           scope_member(value_type_enum, type_name))}},
                    .flags = FunctionDefinition::constexpr_header_definition};
                payload_types.add(header_function(add_function(payload_type)), 2);
            }
            if (!std::ranges::contains(type_names, type_name)) {
                type_names.push_back(type_name);
            }
            setting_names.push_back(title_case(ctx.text(setting_schemas.name[row])));
            backends.push_back(ctx.text(setting_schemas.backend[row]));
            if (auto const provider{controls.options_provider[control_row]}) {
                option_providers.push_back(ctx.text(*provider));
            }
            if (auto const provider{controls.availability_provider[control_row]}) {
                availability_providers.push_back(ctx.text(*provider));
            }
        }
        for (auto const category : decls.items(modules.categories[module_row])) {
            category_names.push_back(title_case(ctx.text(decls.setting_categories.name[category])));
        }

        auto const& settings_store{decls.module_settings_store};
        auto const settings_row{settings_store.index(settings)};
        auto const output_directory{
            std::filesystem::path{ctx.text(settings_store.header[settings_row])}.parent_path()};
        auto const include_directory{
            std::filesystem::path{source_include(ctx, settings)}.parent_path()};
        auto const prelude{settings_store.prelude_lines[settings_row]};
        std::vector<ModuleId> result;
        auto emit_header = [&](std::string_view const name,
                               Nodes const& declarations,
                               std::initializer_list<std::string_view> const type_headers,
                               Nodes const& global = {}) {
            auto header{node_list()};
            header.add(include_dependencies(), 1);
            for (auto const type : type_headers) {
                auto const storage{modules.storage_module[module_row]};
                auto const include_value{
                    type == ctx.text(modules.state_name[module_row])
                        ? source_include(ctx, storage)
                        : (include_directory / (snake_case_type_name(type) + ".h"))
                              .generic_string()};
                header.add(include(store_text(include_value), IncludeStyle::quoted), 1);
            }
            header.new_lines(2);
            if (!prelude.empty()) {
                header.add(raw(join_lines(ctx, prelude)), 2);
            }
            if (auto const scope{settings_store.namespace_name[settings_row]}) {
                header.add(namespace_node(*scope, declarations));
            } else {
                header.append(declarations);
            }
            header.append(global);
            auto const path{output_directory / (snake_case_type_name(name) + ".h")};
            auto const file{add_file({.path = store_text(path.generic_string()),
                                      .nodes = header.build(),
                                      .flags = CppFileDefinition::formatted_header})};
            result.push_back(append_module(store_text(name), file));
        };
        auto add_enum = [&](std::string_view const name, std::vector<std::string> const& names) {
            std::vector<EnumValueId> values;
            for (auto const& value : names) {
                values.push_back(enumerator(store_text(value)));
            }
            emit_header(name, {enumeration(store_text(name), std_types().u8, values)}, {});
        };
        add_enum("GameSetting", setting_names);
        add_enum("GameSettingCategory", category_names);
        add_enum("SettingApplyMode", {"Immediate", "Deferred", "Confirm"});
        add_enum("SettingControlKind",
                 {"Toggle", "Choice", "FloatRange", "IntegerRange", "Custom"});
        add_enum("GameSettingDevice", {"Shared", "KeyboardMouse", "Controller"});
        std::vector<EnumValueId> value_type_enumerators;
        for (auto const& name : type_names) {
            value_type_enumerators.push_back(enumerator(store_text(name)));
        }
        auto value_type_nodes{node_list()};
        value_type_nodes
            .add(enumeration(
                     store_text("GameSettingValueType"), std_types().u8, value_type_enumerators),
                 2)
            .append(payload_types.build());
        auto const scope{settings_store.namespace_name[settings_row]};
        auto const qualified_type{scope ? ctx.text(*scope) + "::GameSettingValueType"
                                        : "::GameSettingValueType"};
        emit_header("GameSettingValueType",
                    value_type_nodes.build(),
                    {},
                    {enum_strings_specialization(ctx, qualified_type, "Name", type_names)});
        auto provider_names = [this](std::vector<std::string>& names,
                                     std::vector<std::string> result) {
            std::ranges::sort(names);
            auto const duplicates{std::ranges::unique(names)};
            names.erase(duplicates.begin(), duplicates.end());
            for (auto const& name : names) {
                result.push_back(title_case(name));
            }
            return result;
        };
        add_enum("GameSettingBackend", provider_names(backends, {}));
        add_enum("GameSettingOptionProvider", provider_names(option_providers, {"None"}));
        add_enum("GameSettingAvailabilityProvider",
                 provider_names(availability_providers, {"Always"}));

        struct RecordField {
            CppTypeId type;
            std::string_view name;
        };

        auto emit_record_header = [&](std::string_view const name,
                                      std::initializer_list<RecordField> fields,
                                      std::initializer_list<std::string_view> const includes) {
            auto members{node_list()};
            for (auto const& [type, member] : fields) {
                members.add(instance_member(type, store_text(member)), 1);
            }
            auto const record_id{
                add_record({.name = this->name(store_text(name)),
                            .children = members.build(),
                            .export_specifier = modules.export_specifier[module_row]})};
            emit_header(name, {record_id}, includes);
        };
        emit_record_header(
            "GameSettingCategoryDescriptor",
            {{named_type("GameSettingCategory"), "id"}, {std_types().string_view, "label"}},
            {"GameSettingCategory"});
        emit_record_header(
            "GameSettingDescriptor",
            {{named_type("GameSetting"), "id"},
             {named_type("GameSettingCategory"), "category"},
             {named_type("GameSettingValueType"), "value_type"},
             {named_type("GameSettingBackend"), "backend"},
             {named_type("SettingApplyMode"), "apply_mode"},
             {named_type("GameSettingDevice"), "device"},
             {named_type("SettingControlKind"), "control_kind"},
             {named_type("GameSettingOptionProvider"), "options_provider"},
             {named_type("GameSettingAvailabilityProvider"), "availability_provider"},
             {decorate_type(std_types().char_, "", " const*"), "name"},
             {std_types().string_view, "label"},
             {std_types().string_view, "tooltip"},
             {std_types().f64, "minimum"},
             {std_types().f64, "maximum"},
             {std_types().f64, "step"},
             {decorate_type(std_types().char_, "", " const*"), "custom_row"}},
            {"GameSetting",
             "GameSettingCategory",
             "GameSettingValueType",
             "GameSettingBackend",
             "SettingApplyMode",
             "GameSettingDevice",
             "SettingControlKind",
             "GameSettingOptionProvider",
             "GameSettingAvailabilityProvider"});

        auto const state_name{modules.state_name[module_row]};
        emit_header(ctx.text(modules.api_name[module_row]),
                    {settings_api(ctx, module, setting_types)},
                    {"GameSetting", ctx.text(state_name)});
        return result;
    }
    auto build_source(LoweringContext& ctx,
                      ModuleHandle const module,
                      SettingsFunctions const& functions) -> Nodes {
        auto const& modules{ctx.declarations.settings_modules};
        auto const& setting_schemas{ctx.declarations.settings};
        auto const& controls{ctx.declarations.setting_controls};
        auto const& category_schemas{ctx.declarations.setting_categories};
        auto const& decls{ctx.declarations};
        auto const module_row{modules.index(module)};
        auto const settings{modules.settings[module_row]};
        auto enum_value = [&](std::string_view const type, std::string_view const name) {
            return scope_member(named_type(type), name);
        };

        std::vector<Syntax> categories;
        for (auto const category : decls.items(modules.categories[module_row])) {
            auto const row{category_schemas.index(category)};
            categories.push_back(init_list({
                enum_value("GameSettingCategory", title_case(ctx.text(category_schemas.name[row]))),
                text_value(ctx.text(category_schemas.label[row])),
            }));
        }
        std::vector<Syntax> descriptors;
        for (auto const setting : decls.items(modules.settings_list[module_row])) {
            auto const row{setting_schemas.index(setting)};
            auto const control_row{controls.index(setting_schemas.control[row])};
            auto const options{controls.options_provider[control_row]};
            auto const availability{controls.availability_provider[control_row]};
            descriptors.push_back(init_list({
                enum_value("GameSetting", title_case(ctx.text(setting_schemas.name[row]))),
                enum_value("GameSettingCategory",
                           title_case(ctx.text(setting_schemas.category[row]))),
                enum_value("GameSettingValueType", setting_type_name(ctx, setting)),
                enum_value("GameSettingBackend",
                           title_case(ctx.text(setting_schemas.backend[row]))),
                enum_value("SettingApplyMode", enum_name(setting_schemas.apply_mode[row])),
                enum_value("GameSettingDevice", enum_name(setting_schemas.device[row])),
                enum_value("SettingControlKind", enum_name(controls.kind[control_row])),
                enum_value("GameSettingOptionProvider",
                           options ? title_case(ctx.text(*options)) : "None"),
                enum_value("GameSettingAvailabilityProvider",
                           availability ? title_case(ctx.text(*availability)) : "Always"),
                text_literal(ctx.text(setting_schemas.name[row])),
                text_value(ctx.text(setting_schemas.label[row])),
                text_value(ctx.optional_text(setting_schemas.tooltip[row]).value_or("")),
                literal(controls.minimum[control_row].value_or(0.0)),
                literal(controls.maximum[control_row].value_or(0.0)),
                literal(controls.step[control_row].value_or(0.0)),
                text_literal(ctx.optional_text(controls.custom_row[control_row]).value_or("")),
            }));
        }

        auto globals{node_list()};
        auto array_type = [&](std::string_view const element, std::size_t const count) {
            return decorate_type(
                template_type(std_types().array,
                              {named_type(element), intern_type(std::to_string(count))}),
                "",
                " const");
        };
        globals
            .add(instance_member(array_type("GameSettingCategoryDescriptor", categories.size()),
                                 store_text("category_descriptors"),
                                 init_list({init_list(categories)})),
                 2)
            .add(instance_member(array_type("GameSettingDescriptor", descriptors.size()),
                                 store_text("descriptors"),
                                 init_list({init_list(descriptors)})));
        auto source{node_list()};
        source.add(namespace_node(store_text(""), globals.build()), 2);
        for (auto function_id : functions.descriptors) {
            source.add(definition(function_id), 2);
        }
        for (auto const setter : functions.setters) {
            source.add(definition(setter), 2);
        }

        auto nodes{source.build()};
        if (auto const namespace_name{decls.module_settings_store.namespace_name[settings]}) {
            return {namespace_node(*namespace_name, nodes)};
        }
        return nodes;
    }
};

} // namespace

auto lower_settings_module(LoweringContext& ctx, ModuleHandle module) -> std::vector<ModuleId> {
    return SettingsLowering{ctx.ir}.lower_settings_module(ctx, module);
}

} // namespace lispb::codegen::detail
