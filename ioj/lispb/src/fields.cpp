#include <lispb/fields.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>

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
                  Predicate declarations) -> ErrorOr<Fields> {
    using Result = ErrorOr<Fields>;

    auto const [form, expected_keyword]{declaration};
    Fields fields;
    fields.span_ = forms.token_span(tokens, form);

    auto const children{forms.children(form)};
    if (children.size() < positionals + 1) {
        return err<Result>(diagnostics.add<DiagnosticKind::PositionalCount>(
            forms.token_span(tokens, form), expected_keyword, positionals));
    }

    fields.positionals_.assign_range(children.subspan(1, positionals));
    auto const count{children.size()};

    for (std::size_t index{positionals + 1}; index < count;) {
        auto const child{children[index]};
        auto const token{forms.token(child)};
        if (tokens.kind(token) == TokenKind::Attribute) {
            if (index + 1 >= count ||
                tokens.kind(forms.token(children[index + 1])) == TokenKind::Attribute) {
                return err<Result>(diagnostics.add<DiagnosticKind::PropertyRequiresAValue>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            auto const keyword{tokens.keyword(token)};
            if (!keyword || !properties || !properties(*keyword)) {
                return err<Result>(diagnostics.add<DiagnosticKind::UnknownProperty>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            if (fields.optional(*keyword)) {
                return err<Result>(diagnostics.add<DiagnosticKind::DuplicateProperty>(
                    forms.token_span(tokens, child), tokens.text(sources.strings(), token)));
            }

            fields.properties_.push_back({children[index + 1], *keyword});
            index += 2;
            continue;
        }

        ++index;
        auto const list{forms.is_list(tokens, child)};
        if ((expected_keyword == LanguageKeyword::Header && !list) ||
            expected_keyword == LanguageKeyword::ExportS7) {
            fields.references_.push_back(child);
            continue;
        }

        if (!list) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::ExpectedAPropertyOrNestedDeclaration>(
                    forms.token_span(tokens, child)));
        }

        auto const keyword{forms.head_keyword(tokens, child)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            auto const head{forms.head(sources.strings(), tokens, child)};
            if (head.empty()) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(
                        forms.token_span(tokens, child)));
            }

            return err<Result>(diagnostics.add<DiagnosticKind::UnexpectedNestedDeclaration>(
                forms.token_span(tokens, child), head));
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
