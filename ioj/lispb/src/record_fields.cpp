#include "semantic_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <set>
#include <span>
#include <vector>

namespace lispb {

auto SemanticAnalyzer::resolve_initializer(TypeId record, std::uint32_t member) -> DiagnosticId {
    auto& records{graph_.records_};
    auto& value{records.member_initializer[member]};
    auto const kind{value.kind};
    if (kind == InitializerKind::absent || kind == InitializerKind::target) {
        return {};
    }

    auto const context{[&] {
        return std::format(
            "Record '{}' member '{}'", declaration_name(record), str(records.member_name[member]));
    }};
    auto const type{records.member_type[member]};
    auto& payloads{records.initializer_values};
    auto const propagate{kind == InitializerKind::type_default};

    switch (type.kind()) {
        case TypeKind::Boolean:
            if (propagate) {
                value = {InitializerKind::boolean, 0};
            } else if (kind != InitializerKind::boolean) {
                return diagnostics_.add<DiagnosticKind::RequiresABooleanInitializer>({}, context());
            }
            return {};
        case TypeKind::IntegerScalar: {
            auto const row{type.integer_scalar().value()};
            auto const& domain{graph_.integer_scalars_};
            auto const minimum{domain.minimum_value[row]};
            auto const maximum{domain.maximum_value[row]};
            if (propagate) {
                value = {InitializerKind::integer,
                         static_cast<std::uint32_t>(payloads.integers.size())};
                payloads.integers.push_back(std::clamp(SignedMagnitude{}, minimum, maximum));
                return {};
            }

            if (kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::RequiresAnIntegerInitializer>({},
                                                                                      context());
            }

            auto const number{payloads.integers[value.index]};
            if ((number < minimum || number > maximum) &&
                !std::ranges::contains(domain.named_codes[row], number, &NamedCode::value)) {
                return diagnostics_.add<DiagnosticKind::IntegerInitializerIsOutOfRange>({},
                                                                                        context());
            }
            return {};
        }
        case TypeKind::FloatingPointScalar: {
            auto const normalize = [&]<typename Float>(InitializerKind destination,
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
                            return diagnostics_.add<DiagnosticKind::InitializerExceedsFloatRange>(
                                {}, context());
                        }
                        result = static_cast<Float>(number);
                        break;
                    }
                    default:
                        return diagnostics_.add<DiagnosticKind::RequiresANumericInitializer>(
                            {}, context());
                }

                value = {destination, static_cast<std::uint32_t>(column.size())};
                column.push_back(result);
                return {};
            };

            if (graph_.floating_point_format(type) == FloatingPointFormat::Ieee754Binary32) {
                return normalize(InitializerKind::float32, payloads.float32_values);
            }
            return normalize(InitializerKind::float64, payloads.float64_values);
        }
        case TypeKind::Record: {
            auto const row{type.record().value()};
            if (propagate && !records.packed[row] && records.constructor_members[row].empty()) {
                return {};
            }
            break;
        }
        default:
            break;
    }

    if (propagate) {
        return diagnostics_.add<DiagnosticKind::UnsupportedTypeDefault>({}, context());
    }
    return diagnostics_.add<DiagnosticKind::IncompatibleScalarInitializer>({}, context());
}

auto SemanticAnalyzer::resolve_record(TypeId record) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const& records{graph_.records_};
    auto const row{record.record().value()};
    auto const record_name{diagnostics_.strings().view(graph_.name(record))};

    std::set<SignedMagnitude> keys;

    auto const start{records.member_ranges[row].start()};
    for (auto const member : records.members(record)) {
        auto const previous{std::span{records.member_name}.subspan(start, member - start)};
        if (std::ranges::contains(previous, records.member_name[member])) {
            return diagnostics_.add<DiagnosticKind::RecordHasAmbiguousField>(
                {}, record_name, diagnostics_.strings().view(records.member_name[member]));
        }

        RETURN_IF_ERROR(resolve_initializer(record, member));

        if (auto const key{records.member_accessor_key[member]}; key.value) {
            auto const ctx{std::format("Record '{}' member '{}'",
                                       record_name,
                                       diagnostics_.strings().view(records.member_name[member]))};
            auto const type{*records.accessor_enum[row]};
            if (type.kind() != TypeKind::Enumeration) {
                return diagnostics_.add<DiagnosticKind::EnumAccessorRequiresADeclaredEnum>({}, ctx);
            }

            auto const& enums{graph_.enums_};
            auto const values{enums.values(type)};
            auto const it{std::ranges::find(
                values, key, [&](std::uint32_t id) { return enums.enumerator_name[id]; })};
            auto const name{diagnostics_.strings().view(key)};
            if (it == values.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownAccessorEnumerator>({}, ctx, name);
            }

            auto const enumerator{*it};
            if (!keys.insert(enums.enumerator_code[enumerator]).second) {
                return diagnostics_.add<DiagnosticKind::DuplicateEnumAccessorKey>({}, ctx, name);
            }
        }
    }

    return {};
}

auto SemanticAnalyzer::analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId {
    using Result = DiagnosticId;
    auto& records{graph_.records_};
    auto const inferred{!constructor.is_valid()};
    auto const arguments{inferred ? std::span<FormId const>{}
                                  : forms_.children(constructor).subspan(1)};
    bool all{};
    if (arguments.size() == 1 &&
        forms_.head_keyword(tokens_, arguments.front()) == LanguageKeyword::Quote) {
        auto const quoted{forms_.children(arguments.front())};
        all = quoted.size() == 2 && quoted[1].kind() == FormKind::Symbol &&
              tokens_.keyword(forms_.token(quoted[1])) == LanguageKeyword::All;
    }

    auto const members{records.members(record)};
    std::vector<std::uint32_t> selected;
    if (!inferred && !all) {
        for (auto const form : arguments) {
            auto const span{forms_.token_span(tokens_, form)};
            auto const key{
                forms_.identifier(diagnostics_, sources_, tokens_, form, "constructor argument")};
            RETURN_IF_ERROR(key);

            auto const member{std::ranges::find(
                members, *key, [&](std::uint32_t id) { return records.member_name[id]; })};
            if (member == members.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownConstructorMember>(
                    span, declaration_name(record), str(*key));
            }

            if (std::ranges::contains(selected, *member)) {
                return diagnostics_.add<DiagnosticKind::DuplicateConstructorArgument>(span);
            }

            selected.push_back(*member);
        }
    }

    for (auto const member : members) {
        auto const absent{records.member_initializer[member].kind == InitializerKind::absent};
        if (all || (inferred && absent)) {
            selected.push_back(member);
        } else if (absent && !std::ranges::contains(selected, member)) {
            return diagnostics_.add<DiagnosticKind::OmittedMemberRequiresInitializer>(
                forms_.token_span(tokens_, constructor),
                declaration_name(record),
                str(records.member_name[member]));
        }
    }

    records.constructor_members.set(record.record().value(), selected);
    return {};
}
}
