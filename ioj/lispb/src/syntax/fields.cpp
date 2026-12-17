#include <lispb/syntax/fields.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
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
    fields.span_ = forms.token_span(tokens, form);
    if (forms.head_keyword(tokens, form) != expected_keyword) {
        return err<Result>(diagnostics.add<DiagnosticKind::expected_form>(
            forms.token_span(tokens, form), expected_keyword));
    }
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
        if (!forms.is_list(tokens, child) && !(allow_references && tokens.reference_name(token))) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::expected_a_property_or_nested_declaration>(
                    forms.token_span(tokens, child)));
        }
        fields.declarations_.push_back(child);
        ++index;
    }
    for (auto const declaration : fields.declarations_) {
        if (!forms.is_list(tokens, declaration) &&
            tokens.reference_name(forms.token(declaration))) {
            continue;
        }
        auto const head{forms.head(sources.strings(), tokens, declaration)};
        if (head.empty()) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::nested_declaration_must_begin_with_a_symbol>(
                    forms.token_span(tokens, declaration)));
        }
        auto const keyword{forms.head_keyword(tokens, declaration)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            return err<Result>(diagnostics.add<DiagnosticKind::unexpected_nested_declaration>(
                forms.token_span(tokens, declaration), head));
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
