#include <lispb/syntax/fields.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace lispb {

auto Fields::make(Diagnostics& diagnostics,
                  Sources const& sources,
                  Tokens const& tokens,
                  Forms const& forms,
                  ClassifiedForm declaration,
                  std::size_t const positionals,
                  Predicate properties,
                  Predicate declarations,
                  bool const allow_references) -> ErrorOr<Fields> {
    using Result = ErrorOr<Fields>;

    auto const [form, expected_keyword]{declaration};
    Fields fields;
    fields.span_ = forms.token_span(tokens, form);

    auto const children{forms.children(form)};
    if (children.size() < positionals + 1) {
        return err<Result>(diagnostics.add<DiagnosticKind::positional_count>(
            forms.token_span(tokens, form), expected_keyword, positionals));
    }

    fields.positionals_.assign_range(children.subspan(1, positionals));
    auto const count{children.size()};

    for (std::size_t index{positionals + 1}; index < count;) {
        auto const child{children[index]};
        auto const token{forms.token(child)};
        if (tokens.kind(token) == TokenKind::attribute) {
            if (index + 1 >= count ||
                tokens.kind(forms.token(children[index + 1])) == TokenKind::attribute) {
                return err<Result>(diagnostics.add<DiagnosticKind::property_requires_a_value>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            auto const keyword{tokens.keyword(token)};
            if (!keyword || !properties || !properties(*keyword)) {
                return err<Result>(diagnostics.add<DiagnosticKind::unknown_property>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            auto const slot{std::to_underlying(*keyword)};
            if (slot >= fields.properties_.size()) {
                fields.properties_.resize(slot + 1U);
            }

            if (fields.properties_[slot]) {
                return err<Result>(diagnostics.add<DiagnosticKind::duplicate_property>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            fields.properties_[slot] = children[index + 1];
            index += 2;
            continue;
        }

        ++index;
        if (!forms.is_list(tokens, child)) {
            if (expected_keyword == LanguageKeyword::header ||
                (allow_references && tokens.reference_name(token))) {
                fields.references_.push_back(child);
                continue;
            }

            return err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_property_or_nested_declaration>(
                    forms.token_span(tokens, child)));
        }

        auto const keyword{forms.head_keyword(tokens, child)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            auto const head{forms.head(sources.strings(), tokens, child)};
            if (head.empty()) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::nested_declaration_must_begin_with_a_symbol>(
                        forms.token_span(tokens, child)));
            }

            return err<Result>(diagnostics.add<DiagnosticKind::unexpected_nested_declaration>(
                forms.token_span(tokens, child), head));
        }

        if (*keyword == LanguageKeyword::projections) {
            if (fields.projections_ != FormId{}) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::only_one_projections_form_is_permitted>(
                        forms.token_span(tokens, child)));
            }

            fields.projections_ = child;
        } else {
            fields.declarations_.push_back({child, *keyword});
        }
    }

    return ok<Result>(std::move(fields));
}

auto Fields::optional(LanguageKeyword name) const -> std::optional<FormId> {
    auto const slot{std::to_underlying(name)};
    return slot < properties_.size() ? properties_[slot] : std::nullopt;
}

auto Fields::required(Diagnostics& diagnostics, LanguageKeyword name) const -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const value{optional(name)};
    if (!value.has_value()) {
        return err<Result>(diagnostics.add<DiagnosticKind::missing_required_property>(span_, name));
    }

    return ok<Result>(*value);
}

} // namespace lispb
