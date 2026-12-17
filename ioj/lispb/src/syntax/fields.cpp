#include <lispb/syntax/fields.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {
auto Fields::make(Diagnostics& diagnostics,
                  Sources const& sources,
                  Tokens const& tokens,
                  Forms const& forms,
                  FormId form,
                  LanguageKeyword const expected_keyword,
                  std::size_t const positionals,
                  Predicate properties,
                  Predicate declarations,
                  bool const allow_references) -> ErrorOr<Fields> {
    using Result = ErrorOr<Fields>;
    Fields fields;
    fields.form_ = form;
    if (forms.head_keyword(tokens, form) != expected_keyword) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_form>(
            forms.token_span(tokens, form), expected_keyword));
    }
    auto const children{forms.children(form)};
    if (children.size() < positionals + 1) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::positional_count>(
            forms.token_span(tokens, form), expected_keyword, positionals));
    }

    auto const count{children.size()};
    for (std::size_t index{positionals + 1}; index < count;) {
        auto const child{children[index]};
        auto const token{forms.token(child)};
        if (tokens.kind(token) == TokenKind::attribute) {
            if (index + 1 >= count ||
                tokens.kind(forms.token(children[index + 1])) == TokenKind::attribute) {
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::property_requires_a_value>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }
            if (std::ranges::any_of(fields.property_indices_, [&](auto previous) {
                    return tokens.identifier(forms.token(children[previous])) ==
                           tokens.identifier(token);
                })) {
                return ioj::err<Result>(diagnostics.add<DiagnosticKind::duplicate_property>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }
            fields.property_indices_.push_back(static_cast<std::uint32_t>(index));
            index += 2;
            continue;
        }
        if (!forms.is_list(tokens, child) && !(allow_references && tokens.reference_name(token))) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_property_or_nested_declaration>(
                    forms.token_span(tokens, child)));
        }
        fields.declarations_.push_back(child);
        ++index;
    }
    for (auto const index : fields.property_indices_) {
        auto const property{forms.child(form, index)};
        auto const keyword{tokens.keyword(forms.token(property))};
        if (!keyword || !properties || !properties(*keyword)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_property>(
                forms.token_span(tokens, property),
                tokens.text(sources.strings(), forms.token(property))));
        }
    }

    for (auto const id : fields.declarations_) {
        auto const declaration{id};
        if (!forms.is_list(tokens, declaration) &&
            tokens.reference_name(forms.token(declaration))) {
            continue;
        }
        auto const head{forms.head(sources.strings(), tokens, declaration)};
        if (head.empty()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::nested_declaration_must_begin_with_a_symbol>(
                    forms.token_span(tokens, declaration)));
        }
        auto const keyword{forms.head_keyword(tokens, declaration)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unexpected_nested_declaration>(
                forms.token_span(tokens, declaration), head));
        }
    }
    return ioj::ok<Result>(std::move(fields));
}
auto Fields::positional(Forms const& forms, std::size_t const index) const -> FormId {
    return forms.child(form_, index + 1);
}

auto Fields::optional(Tokens const& tokens, Forms const& forms, LanguageKeyword const name) const
    -> std::optional<FormId> {
    for (auto const index : property_indices_) {
        if (tokens.keyword(forms.token(forms.child(form_, index))) == name) {
            return forms.child(form_, index + 1);
        }
    }
    return std::nullopt;
}

auto Fields::required(Diagnostics& diagnostics,

                      Tokens const& tokens,
                      Forms const& forms,
                      LanguageKeyword const name) const -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const value{optional(tokens, forms, name)};
    if (!value.has_value()) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::missing_required_property>(
            forms.token_span(tokens, form_), name));
    }
    for (auto const index : fields.property_indices_) {
        auto const property{forms.child(form, index)};
        auto const keyword{tokens.keyword(forms.token(property))};
        if (!keyword || !properties || !properties(*keyword)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_property>(
                forms.token_span(tokens, property),
                tokens.text(sources.strings(), forms.token(property))));
        }
    }

    for (auto const id : fields.declarations_) {
        auto const declaration{id};
        if (!forms.is_list(tokens, declaration) &&
            tokens.reference_name(forms.token(declaration))) {
            continue;
        }
        auto const head{forms.head(sources.strings(), tokens, declaration)};
        if (head.empty()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::nested_declaration_must_begin_with_a_symbol>(
                    forms.token_span(tokens, declaration)));
        }
        auto const keyword{forms.head_keyword(tokens, declaration)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unexpected_nested_declaration>(
                forms.token_span(tokens, declaration), head));
        }
    }
    return ioj::ok<Result>(*value);
}

auto Fields::declarations() const -> std::span<FormId const> {
    return declarations_;
}

} // namespace lispb
