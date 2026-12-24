#include <lispb/fields.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace lispb {

auto property_key(Tokens const& tokens, Forms const& forms, std::span<FormId const> parts)
    -> std::optional<FormId> {
    if (parts.size() != 2 || parts[0].kind() != FormKind::List) {
        return std::nullopt;
    }

    auto const quoted{forms.children(parts[0])};
    if (quoted.size() != 2 || quoted[0].kind() != FormKind::Symbol ||
        tokens.keyword(forms.token(quoted[0])) != LanguageKeyword::Quote ||
        quoted[1].kind() != FormKind::Symbol) {
        return std::nullopt;
    }

    return quoted[1];
}

auto Fields::make(Diagnostics& diagnostics,
                  Sources const& sources,
                  Tokens const& tokens,
                  Forms const& forms,
                  ClassifiedForm declaration,
                  std::size_t const positionals,
                  Predicate properties,
                  Predicate declarations) -> ErrorOr<Fields> {
    using Result = ErrorOr<Fields>;

    auto const [form, expected_keyword]{declaration};
    Fields fields;
    fields.span_ = forms.token_span(tokens, form);

    auto const children{forms.children(form)};
    if (children.size() < positionals + 1) {
        return err<Result>(diagnostics.add<DiagnosticKind::PositionalCount>(
            fields.span_, expected_keyword, positionals));
    }

    fields.positionals_.assign_range(children.subspan(1, positionals));

    for (auto const child : children.subspan(positionals + 1)) {
        if (is_leaf(child.kind())) {
            if (expected_keyword == LanguageKeyword::Header) {
                fields.references_.push_back(child);
                continue;
            }

            return err<Result>(
                diagnostics.add<DiagnosticKind::ExpectedAPropertyOrNestedDeclaration>(
                    forms.token_span(tokens, child)));
        }

        auto const parts{forms.children(child)};
        if (auto const key{property_key(tokens, forms, parts)}) {
            auto const token{forms.token(*key)};
            auto const keyword{tokens.keyword(token)};
            if (!keyword || !properties || !properties(*keyword)) {
                return err<Result>(diagnostics.add<DiagnosticKind::UnknownProperty>(
                    forms.token_span(tokens, *key), tokens.text(sources.strings(), token)));
            }

            if (fields.optional(*keyword)) {
                return err<Result>(diagnostics.add<DiagnosticKind::DuplicateProperty>(
                    forms.token_span(tokens, *key), tokens.text(sources.strings(), token)));
            }

            fields.properties_.push_back({parts[1], *keyword});
            continue;
        }

        if (parts.empty() || parts.front().kind() != FormKind::Symbol) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
                    forms.token_span(tokens, child)));
        }

        auto const head{forms.token(parts.front())};
        auto const keyword{tokens.keyword(head)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            return err<Result>(diagnostics.add<DiagnosticKind::UnexpectedNestedDeclaration>(
                forms.token_span(tokens, child), tokens.text(sources.strings(), head)));
        }

        fields.declarations_.push_back({child, *keyword});
    }

    return ok<Result>(std::move(fields));
}

auto Fields::optional(LanguageKeyword name) const -> std::optional<FormId> {
    for (auto const [form, keyword] : properties_) {
        if (keyword == name) {
            return form;
        }
    }

    return std::nullopt;
}

auto Fields::required(Diagnostics& diagnostics, LanguageKeyword name) const -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const value{optional(name)};
    if (!value.has_value()) {
        return err<Result>(diagnostics.add<DiagnosticKind::MissingRequiredProperty>(span_, name));
    }

    return ok<Result>(*value);
}

} // namespace lispb
