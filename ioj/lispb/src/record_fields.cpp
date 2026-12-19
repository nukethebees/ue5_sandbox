#include <lispb/record_fields.h>

#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <span>
#include <vector>

namespace lispb {

auto scheme_field_name(Strings const& strings, StringId name) -> std::string {
    std::string key{strings.view(name)};
    std::ranges::replace(key, '_', '-');
    return key;
}

auto reader_needs_construction(Records const& records, TypeId record) -> bool {
    return std::ranges::any_of(records.constructor_members[record.index()], [&](auto member) {
        return !records.member_s7[member].flags.exclude() &&
               records.member_initializer[member].kind == InitializerKind::absent;
    });
}

auto SchemaAnalyzer::resolve_initializer(TypeId record, std::uint32_t member) -> DiagnosticId {
    auto& records{graph.records};
    auto& value{records.member_initializer[member]};
    auto const kind{value.kind};
    if (kind == InitializerKind::absent || kind == InitializerKind::target) {
        return {};
    }

    auto const context{[&] {
        return std::format(
            "Record '{}' member '{}'", declaration_name(record), str(records.member_name[member]));
    }};
    auto const ref{records.member_type[member]};
    auto const type{ref.type};
    auto const row{type.index()};
    auto& payloads{semantic.initializers};
    auto const propagate{kind == InitializerKind::type_default};

    if (ref.by_value()) {
        switch (type.kind()) {
            case LanguageKeyword::bool_:
                if (propagate) {
                    value = {InitializerKind::boolean, 0};
                } else if (kind != InitializerKind::boolean) {
                    return diagnostics.add<DiagnosticKind::requires_a_boolean_initializer>(
                        {}, context());
                }
                return {};
            case LanguageKeyword::integer_scalar: {
                auto const& domain{graph.integer_scalars};
                auto const minimum{domain.minimum_value[row]};
                auto const maximum{domain.maximum_value[row]};
                if (propagate) {
                    value = {InitializerKind::integer,
                             static_cast<std::uint32_t>(payloads.integers.size())};
                    payloads.integers.push_back(std::clamp(SignedMagnitude{}, minimum, maximum));
                    return {};
                }

                if (kind != InitializerKind::integer) {
                    return diagnostics.add<DiagnosticKind::requires_an_integer_initializer>(
                        {}, context());
                }

                auto const number{payloads.integers[value.index]};
                if ((number < minimum || number > maximum) &&
                    !std::ranges::contains(domain.named_codes[row], number, &NamedCode::value)) {
                    return diagnostics.add<DiagnosticKind::integer_initializer_is_out_of_range>(
                        {}, context());
                }
                return {};
            }
            case LanguageKeyword::floating_point: {
                auto const normalize =
                    [&]<typename Float>(InitializerKind destination,
                                        std::vector<Float>& column) -> DiagnosticId {
                    if (kind == destination) {
                        return {};
                    }

                    Float result{};
                    switch (kind) {
                        case InitializerKind::type_default:
                            break;
                        case InitializerKind::integer: {
                            auto const number{payloads.integers[value.index]};
                            result = static_cast<Float>(number.magnitude);
                            if (number.negative) {
                                result = -result;
                            }
                            break;
                        }
                        case InitializerKind::float32:
                            result = payloads.float32_values[value.index];
                            break;
                        case InitializerKind::float64: {
                            auto const number{payloads.float64_values[value.index]};
                            if (std::abs(number) > std::numeric_limits<Float>::max()) {
                                return diagnostics
                                    .add<DiagnosticKind::initializer_exceeds_float_range>(
                                        {}, context());
                            }
                            result = static_cast<Float>(number);
                            break;
                        }
                        default:
                            return diagnostics.add<DiagnosticKind::requires_a_numeric_initializer>(
                                {}, context());
                    }

                    value = {destination, static_cast<std::uint32_t>(column.size())};
                    column.push_back(result);
                    return {};
                };

                if (graph.float_formats[row] == LanguageKeyword::ieee754_binary32) {
                    return normalize(InitializerKind::float32, payloads.float32_values);
                }
                return normalize(InitializerKind::float64, payloads.float64_values);
            }
            case LanguageKeyword::record:
                if (propagate && !records.packed[row] && records.constructor_members[row].empty()) {
                    return {};
                }
                break;
            case LanguageKeyword::external_type:
                if (!propagate) {
                    return {};
                }
                break;
            default:
                break;
        }
    }

    if (propagate) {
        return diagnostics.add<DiagnosticKind::unsupported_type_default>({}, context());
    }
    return diagnostics.add<DiagnosticKind::incompatible_scalar_initializer>({}, context());
}

auto SchemaAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const& records{graph.records};
    auto const row{record.index()};
    auto const record_name{diagnostics.strings().view(graph.name(record))};

    std::set<SignedMagnitude> keys;

    auto const start{records.member_ranges[row].start()};
    for (auto const member : records.members(record)) {
        auto const previous{std::span{records.member_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, records.member_name[member])) {
            return diagnostics.add<DiagnosticKind::record_has_ambiguous_field>(
                {}, record_name, diagnostics.strings().view(records.member_name[member]));
        }

        RETURN_IF_ERROR(resolve_initializer(record, member));

        if (auto const key{records.member_accessor_key[member]}; key.value) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       diagnostics.strings().view(records.member_name[member]))};
            auto const type{records.accessor_enum[row]};
            if (type.kind() != LanguageKeyword::enum_) {
                return diagnostics.add<DiagnosticKind::enum_accessor_requires_a_declared_enum>({},
                                                                                               ctx);
            }

            auto const& enums{graph.enums};
            auto const values{enums.values(type)};
            auto const it{std::ranges::find(
                values, key, [&](std::uint32_t id) { return enums.enumerator_name[id]; })};
            auto const name{diagnostics.strings().view(key)};
            if (it == values.end()) {
                return diagnostics.add<DiagnosticKind::unknown_accessor_enumerator>({}, ctx, name);
            }

            auto const enumerator{*it};
            if (!keys.insert(enums.enumerator_code[enumerator]).second) {
                return diagnostics.add<DiagnosticKind::duplicate_enum_accessor_key>({}, ctx, name);
            }
        }
    }

    return {};
}

auto SchemaAnalyzer::analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& records{graph.records};
    auto const inferred{constructor == FormId{}};
    auto const arguments{inferred ? std::span<FormId const>{}
                                  : forms.children(constructor).subspan(1)};
    bool all{};
    if (arguments.size() == 1 &&
        forms.head_keyword(tokens, arguments.front()) == LanguageKeyword::quote) {
        auto const quoted{forms.children(arguments.front())};
        all = quoted.size() == 2 && forms.is_bare(tokens, quoted[1]) &&
              tokens.keyword(forms.token(quoted[1])) == LanguageKeyword::all;
    }

    auto const members{records.members(record)};
    std::vector<std::uint32_t> selected;
    if (!inferred && !all) {
        for (auto const form : arguments) {
            auto const span{forms.token_span(tokens, form)};
            auto const key{symbol(form, "constructor argument")};
            RETURN_IF_ERROR(key);

            auto const member{std::ranges::find(
                members, *key, [&](std::uint32_t id) { return records.member_name[id]; })};
            if (member == members.end()) {
                return diagnostics.add<DiagnosticKind::unknown_constructor_member>(
                    span, declaration_name(record), str(*key));
            }

            if (std::ranges::contains(selected, *member)) {
                return diagnostics.add<DiagnosticKind::duplicate_constructor_argument>(span);
            }

            selected.push_back(*member);
        }
    }

    for (auto const member : members) {
        auto const absent{records.member_initializer[member].kind == InitializerKind::absent};
        if (all || (inferred && absent)) {
            selected.push_back(member);
        } else if (absent && !std::ranges::contains(selected, member)) {
            return diagnostics.add<DiagnosticKind::omitted_member_requires_initializer>(
                forms.token_span(tokens, constructor),
                declaration_name(record),
                str(records.member_name[member]));
        }
    }

    records.constructor_members.set(record.index(), selected);
    return {};
}
}
