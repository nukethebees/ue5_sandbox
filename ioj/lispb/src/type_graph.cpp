#include <lispb/schema/type_graph.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/resolved_children.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/tagged_union_types.h>
#include <lispb/schema/type_definitions.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb {

class TypeGraphBuilder {
  public:
    TypeGraphBuilder(Diagnostics& diagnostics, Manifest const& manifest)
        : diagnostics_{diagnostics}
        , manifest_{manifest}
        , store_{manifest.declarations} {}

    auto build() -> ErrorOr<TypeGraph> {
        using Result = ErrorOr<TypeGraph>;

        initialize_graph();

        auto register_type = [&](TypeId type, StringId name) {
            graph_.types_.push_back(type);
            graph_.names_[graph_.index(type)] = name;
        };

        register_type(TypeId::boolean(), diagnostics_.strings().intern("bool"));
        for (auto const& [id, binding] : store_.bindings) {
            auto const source{binding.declaration};
            if (source.kind() == LanguageKeyword::tagged_union) {
                auto const tag{store_.tagged_unions.tag_enum[source]};
                register_type(TypeId{tag}, store_.enums.name[tag]);
                graph_.targets_[store_.tagged_unions.tag_type[source]] = TypeId{tag};
            }

            register_type(TypeId{source}, binding.name);
        }

        for (auto const& [ref, id] : store_.type_refs.targets) {
            graph_.targets_[ref] = TypeId{store_.bindings.at(id).declaration};
        }

        for (auto type : graph_.types()) {
            if (type.kind() == LanguageKeyword::enum_) {
                RETURN_IF_ERROR(
                    graph_.enum_domains_.append(diagnostics_, store_, type.declaration()));
            }
        }

        RETURN_IF_ERROR(check_cycles(Edges::tables));
        for (auto type : graph_.types()) {
            RETURN_IF_ERROR(resolve_definition(type));
        }

        RETURN_IF_ERROR(resolve_settings());
        RETURN_IF_ERROR(check_cycles(Edges::aggregate));
        ASSIGN_OR_RETURN(graph_.bit_layouts_,
                         resolve_bit_layouts(diagnostics_, store_, graph_, aggregate_order_));
        return ok<Result>(std::move(graph_));
    }

  private:
    void initialize_graph() {
        auto const& declarations{store_};
        auto const enum_count{declarations.enums.name.size()};
        graph_.enum_domains_ = EnumDomains{enum_count};
        graph_.declarations_ = &declarations;

        std::uint32_t count{};
        auto reserve_kind = [&](LanguageKeyword kind, std::size_t rows) {
            graph_.bases_[std::to_underlying(kind)] = count;
            count += static_cast<std::uint32_t>(rows);
        };

        reserve_kind(LanguageKeyword::enum_, enum_count);
        reserve_kind(LanguageKeyword::enum_array, declarations.enum_arrays.name.size());
        reserve_kind(LanguageKeyword::integer_scalar, declarations.integer_scalars.name.size());
        reserve_kind(LanguageKeyword::record, declarations.records.name.size());
        reserve_kind(LanguageKeyword::table, declarations.soas.name.size());
        reserve_kind(LanguageKeyword::facade, declarations.facades.name.size());
        reserve_kind(LanguageKeyword::tagged_union, declarations.tagged_unions.name.size());
        reserve_kind(LanguageKeyword::external_type, declarations.external_count);
        reserve_kind(LanguageKeyword::floating_point, declarations.float_count);
        reserve_kind(LanguageKeyword::bool_, 1);

        graph_.names_.resize(count);
        graph_.targets_.resize(declarations.type_refs.name.size(), TypeId::boolean());
        graph_.settings_.resize(declarations.settings.name.size());

        auto& definitions{graph_.definitions_};
        auto& arrays{definitions.enum_arrays};
        auto const array_count{declarations.enum_arrays.name.size()};
        arrays.index_type.resize(array_count);
        arrays.value_type.resize(array_count);
        arrays.field_names.resize(array_count);
        definitions.scalar_relationships.resize(declarations.integer_scalars.name.size());

        auto& records{definitions.records};
        auto const record_count{declarations.records.name.size()};
        records.members.resize(record_count);
        records.fields.resize(record_count);
        records.readers.resize(record_count);
        records.arguments.resize(record_count);

        auto const table_count{declarations.soas.name.size()};
        definitions.soas.columns.resize(table_count);
        definitions.soas.equivalent_type.resize(table_count);

        auto const union_count{declarations.tagged_unions.name.size()};
        definitions.tagged_unions.tag.resize(union_count);
        definitions.tagged_unions.cases.resize(union_count);
    }

    auto str(StringId id) const -> std::string {
        return std::string{diagnostics_.strings().view(id)};
    }
    auto declaration_name(TypeId id) const -> std::string { return str(graph_.name(id)); }

    auto validate_enum_array(DeclarationHandle array) -> DiagnosticId {

        auto const& arrays{store_.enum_arrays};
        auto const name{str(arrays.name[array])};

        auto const context{std::format("Enum-array '{}'", name)};

        auto const index{arrays.index_type[array]};
        auto const source{graph_.type(index).declaration()};
        if (!source.value || source.kind() != LanguageKeyword::enum_ ||
            !store_.enums.enum_array[source] || !store_.type_refs.plain(index)) {
            return diagnostics_.add<DiagnosticKind::index_must_be_an_enum_with_enum_array_true>(
                {}, context);
        }

        auto const value{arrays.value_type[array]};
        if (graph_.type(value).kind() == LanguageKeyword::enum_array) {
            return diagnostics_.add<DiagnosticKind::cannot_contain_another_enum_array>({}, context);
        }

        return {};
    }

    auto validate_tagged_union(DeclarationHandle owner) -> DiagnosticId {
        auto const& unions{store_.tagged_unions};
        auto const name{str(unions.name[owner])};

        auto const tag{unions.tag_enum[owner]};
        auto const& domains{graph_.enum_domains()};
        auto const domain{domains.find(tag)};

        auto const cases{store_.items(unions.cases[owner])};
        auto const& index{domains.indices[domain]};
        if (!index.unique_codes || !index.nonnegative) {
            return diagnostics_
                .add<DiagnosticKind::tagged_union_needs_unique_nonnegative_numeric_tag_codes>({},
                                                                                              name);
        }

        auto const values{store_.items(store_.enums.values[tag])};
        auto const count{values.size()};

        for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
            if (index.live_ordinals[ordinal] != (ordinal < cases.size())) {
                return diagnostics_
                    .add<DiagnosticKind::tagged_union_must_have_one_case_per_live_tag>(
                        {}, name, str(store_.enumerators.name[values[ordinal]]));
            }
        }

        if (domains.signedness[domain] == EnumSignedness::signed_) {
            return diagnostics_.add<DiagnosticKind::tagged_union_requires_an_unsigned_tag>({},
                                                                                           name);
        }

        return {};
    }

    auto validate_integer_scalar(lispb::DeclarationHandle const& scalar) -> DiagnosticId {
        auto const& representations{store_.integer_scalars};
        auto const ctx{std::format("Integer scalar '{}'", str(representations.name[scalar]))};

        if (representations.relationship[scalar].has_value()) {

            auto const relation_kind{
                store_.semantic_relations.kind[*representations.relationship[scalar]]};
            if (is_schema_relation_unsigned_index_relation(relation_kind) &&
                store_.integer_domains.signedness[representations.domain[scalar]]) {
                return diagnostics_
                    .add<DiagnosticKind::relationship_s_requires_an_unsigned_integer_scalar>(
                        {}, ctx, relation_kind);
            }
        }

        return {};
    }

    auto relationship(std::optional<lispb::SemanticRelationId> const source,
                      std::string_view const ctx) -> ErrorOr<TypeRefId> {
        using Result = ErrorOr<TypeRefId>;

        if (!source) {
            return ok<Result>(TypeRefId{});
        }

        auto const relation{*source};
        auto const target{store_.semantic_relations.target[relation]};
        if (!graph_.type(target).declaration().value ||
            graph_.type(target).kind() == LanguageKeyword::external_type) {
            return err<Result>(
                diagnostics_.add<
                    DiagnosticKind::relationship_target_must_resolve_to_a_declared_semantic_type>(
                    {},
                    ctx,
                    str(store_.type_refs.name[store_.semantic_relations.target[relation]])));
        }

        return ok<Result>(target);
    }

    auto enum_array_field_names(TypeRefId index) -> ErrorOr<std::vector<StringId>> {
        using Result = ErrorOr<std::vector<StringId>>;

        auto const enumeration{graph_.type(index).declaration()};
        auto const values{store_.items(store_.enums.values[enumeration])};
        auto const& enumerators{store_.enumerators};

        std::vector<StringId> names;
        names.reserve(values.size());
        std::set<StringId> seen;

        for (auto const value : values) {
            auto const name{enumerators.serialized_name[value].value_or(enumerators.name[value])};
            auto const key{diagnostics_.strings().view(name)};
            if (key.empty() ||
                key.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                    std::string_view::npos) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::invalid_s7_field_name>({}, key));
            }

            if (!seen.insert(name).second) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
            }

            names.push_back(name);
        }

        return ok<Result>(std::move(names));
    }

    auto resolve_definition(TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const source{type.declaration()};
        auto& definitions{graph_.definitions_};

        switch (type.kind()) {
            case LanguageKeyword::integer_scalar:
                RETURN_IF_ERROR(validate_integer_scalar(source));
                ASSIGN_OR_RETURN(
                    definitions.scalar_relationships[type],
                    relationship(store_.integer_scalars.relationship[source], "Integer scalar"));
                return {};
            case lispb::LanguageKeyword::enum_array: {
                RETURN_IF_ERROR(validate_enum_array(source));
                auto& arrays{definitions.enum_arrays};
                auto const& schemas{store_.enum_arrays};
                arrays.index_type[type] = schemas.index_type[source];
                arrays.value_type[type] = schemas.value_type[source];
                if (schemas.s7_projection[source]) {
                    ASSIGN_OR_RETURN(arrays.field_names[type],
                                     enum_array_field_names(arrays.index_type[type]));
                }

                return {};
            }
            case lispb::LanguageKeyword::record:
            case lispb::LanguageKeyword::tagged_union: {
                auto const tagged{type.kind() == LanguageKeyword::tagged_union};
                if (tagged) {
                    RETURN_IF_ERROR(validate_tagged_union(source));
                } else {
                    ASSIGN_OR_RETURN(definitions.records.fields[type],
                                     record_fields(diagnostics_, store_, graph_, source));
                }

                auto const children{tagged ? store_.tagged_unions.cases[source]
                                           : store_.records.members[source]};

                std::vector<ResolvedChildId> resolved_children;
                auto& values{definitions.children};
                auto const& authored{store_.child_occurrences};

                for (auto const child : store_.items(children)) {
                    auto const id{values.append()};
                    values.source[id] = child;
                    values.name[id] = authored.name[child];

                    if (!tagged || authored.type[child].value != 0) {
                        values.semantic_type[id] = authored.type[child];
                        if (!values.name[id].value) {
                            values.name[id] = graph_.name(graph_.type(values.semantic_type[id]));
                        }
                    }

                    if (!tagged && graph_.type(authored.type[child]) == TypeId::boolean() &&
                        store_.type_refs.form[authored.type[child]] == LanguageKeyword::value) {
                        auto const kind{authored.initializer[child].kind};
                        if (kind != InitializerKind::absent && kind != InitializerKind::boolean &&
                            kind != InitializerKind::type_default &&
                            kind != InitializerKind::target) {
                            return diagnostics_.add<DiagnosticKind::requires_a_boolean_initializer>(
                                {}, str(authored.name[child]));
                        }
                    }

                    values.count[id] = authored.count[child];
                    ASSIGN_OR_RETURN(
                        values.relationship[id],
                        relationship(authored.relationship[child], "Child occurrence"));
                    values.default_value[id] = authored.packed_default[child];
                    resolved_children.push_back(id);
                }

                if (tagged) {
                    auto const& schemas{store_.tagged_unions};
                    auto& types{definitions.tagged_unions};
                    auto const tag{values.append()};
                    values.name[tag] = diagnostics_.strings().intern("kind");
                    values.semantic_type[tag] = schemas.tag_type[source];

                    auto const& domains{graph_.enum_domains()};
                    auto const enumeration{schemas.tag_enum[source]};
                    auto const domain{domains.find(enumeration)};
                    auto const enumerators{store_.items(store_.enums.values[enumeration])};
                    std::vector<ResolvedCase> cases;
                    cases.reserve(resolved_children.size());

                    for (auto child : resolved_children) {
                        auto const ordinal{cases.size()};
                        cases.push_back({child,
                                         enumerators[ordinal],
                                         domains.code(domain, ordinal)->magnitude});
                    }

                    types.tag[type] = tag;
                    types.set_cases(type, cases);
                    return {};
                }

                auto& records{definitions.records};
                records.set_members(type, resolved_children);
                if (store_.records.s7_projection[source]) {
                    auto& reader{records.readers[type]};
                    ASSIGN_OR_RETURN(
                        records.arguments[type],
                        resolve_record_arguments(
                            reader, diagnostics_, store_, graph_, records.fields[type], source));
                }

                return {};
            }
            case lispb::LanguageKeyword::table: {
                auto& column_definitions{definitions.soa_columns};
                auto const& members{store_.soa_members};
                auto& soas{definitions.soas};

                std::vector<SoaColumnId> columns;

                for (auto const member_id : store_.items(store_.soas.members[source])) {
                    auto const member{member_id};
                    auto const resolved{members.type[member]};

                    auto const column{column_definitions.append()};
                    column_definitions.semantic_type[column] = resolved;
                    ASSIGN_OR_RETURN(column_definitions.relationship[column],
                                     relationship(members.relationship[member],
                                                  std::format("SOA '{}' member '{}'",
                                                              str(store_.soas.name[source]),
                                                              str(members.name[member]))));
                    columns.push_back(column);
                }

                soas.set_columns(type, columns);
                soas.equivalent_type[type] =
                    store_.soas.equivalent_type[source].value_or(TypeRefId{});

                return {};
            }
            default:
                return {};
        }
    }

    auto resolve_settings() -> DiagnosticId {
        auto const& modules{store_.settings_modules};
        auto const& settings{store_.settings};
        auto const& fields{graph_.definitions_.records.fields};
        for (auto module : manifest_.modules) {
            if (module.kind() != LanguageKeyword::settings_module) {
                continue;
            }

            auto const state{graph_.type(modules.storage[module])};
            if (state.kind() != LanguageKeyword::record) {
                return diagnostics_.add<
                    DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                    modules.span[module]);
            }

            for (auto setting : store_.items(modules.settings_list[module])) {
                auto const group{fields[state].find(settings.category[setting])};
                if (!group || group->storage.value) {
                    return diagnostics_
                        .add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                            settings.span[setting]);
                }

                auto const category{graph_.type(store_.child_occurrences.type[group->member])};
                if (category.kind() != LanguageKeyword::record) {
                    return diagnostics_
                        .add<DiagnosticKind::
                                 declare_the_settings_storage_record_before_the_settings_module>(
                            settings.span[setting]);
                }

                auto const field{fields[category].find(settings.name[setting])};
                if (!field) {
                    return diagnostics_
                        .add<DiagnosticKind::setting_has_no_matching_state_record_member>(
                            settings.span[setting]);
                }

                graph_.settings_[setting] = *field;
            }
        }

        return {};
    }

    enum class Edges { tables, aggregate };
    auto check_cycles(Edges edges) -> DiagnosticId {
        using Result = DiagnosticId;

        std::vector<std::uint8_t> states(graph_.slot_count());
        std::vector<TypeId> path;
        auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
            using Result = DiagnosticId;

            auto& state{states[graph_.index(type)]};
            if (state == 2) {
                return {};
            }

            if (state == 1) {
                if (edges == Edges::tables) {
                    return diagnostics_.add<DiagnosticKind::cyclic_nested_soa>(
                        {}, declaration_name(type));
                }

                std::string message;

                for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                    message += declaration_name(*it) + " -> ";
                }

                message += declaration_name(type);
                return diagnostics_.add<DiagnosticKind::illegal_by_value_aggregate_cycle>({},
                                                                                          message);
            }

            state = 1;
            path.push_back(type);
            auto follow = [&](TypeId next) { return self(self, next); };

            if (edges == Edges::tables) {
                RETURN_IF_ERROR(resolve_table(type, follow));
            } else {
                RETURN_IF_ERROR(aggregate_edges(type, follow));
            }

            path.pop_back();
            if (edges == Edges::aggregate) {
                aggregate_order_.push_back(type);
            }

            state = 2;
            return {};
        };

        for (auto type : graph_.types()) {
            RETURN_IF_ERROR(visit(visit, type));
        }

        return {};
    }

    auto resolve_table(TypeId type, auto follow) -> DiagnosticId {
        using Result = DiagnosticId;

        if (type.kind() != LanguageKeyword::table) {
            return {};
        }

        auto const& members{store_.soa_members};
        auto const schema{type.declaration()};

        auto& table{graph_.tables_[schema]};
        table.mapped = store_.soas.equivalent_type[schema].has_value();
        std::set<std::string> leaves;
        auto append = [&](TableColumn column) -> DiagnosticId {
            auto const member{column.path.back()};
            auto const& name{column.name};
            if (!graph_.nested(member).value && !leaves.insert(name).second) {
                return diagnostics_
                    .add<DiagnosticKind::single_allocation_flattened_leaf_name_collision>({}, name);
            }

            table.columns.push_back(std::move(column));
            return {};
        };

        for (auto member : store_.items(store_.soas.members[schema])) {
            auto const name{members.name[member]};
            if (!table.direct.emplace(name, member).second) {
                return diagnostics_.add<DiagnosticKind::contains_duplicate_name>(
                    {},
                    std::format("Table '{}' columns", str(store_.soas.name[schema])),
                    str(name));
            }

            if (members.mask_field[member]) {
                table.mask_members.push_back(member);
            }

            table.mapped &= members.equivalent_member[member].has_value();
            auto const occurrence{members.type[member]};
            auto const target{graph_.type(occurrence)};
            auto const child{target.kind() == LanguageKeyword::table &&
                                     store_.type_refs.plain(occurrence)
                                 ? target.declaration()
                                 : DeclarationHandle{}};
            graph_.nested_.emplace(member, child);
            RETURN_IF_ERROR(append({str(name), {member}}));
            if (child.value) {
                RETURN_IF_ERROR(follow(target));
                auto const& nested{graph_.table(child)};
                table.mapped &= nested.mapped;

                for (auto const& leaf : nested.columns) {
                    TableColumn column{std::format("{}_{}", str(name), leaf.name), {member}};
                    column.path.append_range(leaf.path);
                    RETURN_IF_ERROR(append(std::move(column)));
                }
            }
        }

        return {};
    }

    auto aggregate_edges(TypeId type, auto visit) const -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& definitions{graph_.definitions_};
        auto follow = [&](TypeRefId const reference) -> DiagnosticId {
            using Result = DiagnosticId;

            if (is_valid(reference) && store_.type_refs.form[reference] == LanguageKeyword::value) {
                RETURN_IF_ERROR(visit(graph_.type(reference)));
            }

            return {};
        };

        switch (type.kind()) {
            case LanguageKeyword::enum_array:
                RETURN_IF_ERROR(follow(definitions.enum_arrays.value_type[type]));

                break;
            case LanguageKeyword::record: {
                for (auto const id : definitions.records.members_of(type)) {
                    RETURN_IF_ERROR(follow(definitions.children.semantic_type[id]));
                }
                break;
            }
            case LanguageKeyword::tagged_union:
                RETURN_IF_ERROR(follow(
                    definitions.children.semantic_type[definitions.tagged_unions.tag[type]]));

                for (auto const id : definitions.tagged_unions.cases_of(type)) {
                    RETURN_IF_ERROR(follow(definitions.children.semantic_type[id.child]));
                }
                break;

            default:
                break;
        }

        return {};
    }

    Diagnostics& diagnostics_;
    Manifest const& manifest_;
    Declarations const& store_;
    TypeGraph graph_;
    std::vector<TypeId> aggregate_order_;
};

auto TypeGraph::index(TypeId const id) const -> std::uint32_t {
    assert(is_valid(id));
    auto const row{bases_[std::to_underlying(id.kind())] + id.index()};
    assert(row < slot_count());
    return row;
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    return names_[index(id)];
}

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph> {
    return TypeGraphBuilder{diagnostics, manifest}.build();
}

} // namespace lispb
