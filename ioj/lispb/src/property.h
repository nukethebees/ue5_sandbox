#pragma once

#include <ioj/enum_traits.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/tokens.h>

#include <bitset>
#include <optional>
#include <span>
#include <utility>

namespace lispb {

using KeywordMask = std::bitset<std::to_underlying(ioj::enum_max<LanguageKeyword>) + 1u>;

inline auto property_key(Tokens const& tokens, Forms const& forms, std::span<FormId const> parts)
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

inline auto property_keyword(Tokens const& tokens, Forms const& forms, FormId child)
    -> std::optional<LanguageKeyword> {
    if (child.kind() == FormKind::List) {
        if (auto key{property_key(tokens, forms, forms.children(child))}) {
            return tokens.keyword(forms.token(*key));
        }
    }

    return std::nullopt;
}

inline auto unexpected_child(Diagnostics& diagnostics,
                             Tokens const& tokens,
                             Forms const& forms,
                             FormId child) -> FailureId {
    auto const span{forms.token_span(tokens, child)};
    if (is_leaf(child.kind())) {
        return diagnostics.add<DiagnosticKind::ExpectedAPropertyOrNestedDeclaration>(span);
    }

    auto const parts{forms.children(child)};
    if (auto key{property_key(tokens, forms, parts)}) {
        return diagnostics.add<DiagnosticKind::UnknownProperty>(forms.token_span(tokens, *key),
                                                                tokens.text_id(forms.token(*key)));
    }

    if (parts.empty() || parts.front().kind() != FormKind::Symbol) {
        return diagnostics.add<DiagnosticKind::NestedDeclarationMustBeginWithASymbol>(span);
    }

    return diagnostics.add<DiagnosticKind::UnexpectedNestedDeclaration>(
        span, tokens.text_id(forms.token(parts.front())));
}

inline auto duplicate_property(Diagnostics& diagnostics,
                               Tokens const& tokens,
                               Forms const& forms,
                               FormId child) -> FailureId {
    auto const key{*property_key(tokens, forms, forms.children(child))};
    return diagnostics.add<DiagnosticKind::DuplicateProperty>(forms.token_span(tokens, key),
                                                              tokens.text_id(forms.token(key)));
}

inline auto unique_property(Diagnostics& diagnostics,
                            Tokens const& tokens,
                            Forms const& forms,
                            FormId child,
                            KeywordMask& seen) -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;
    auto const key{property_keyword(tokens, forms, child)};
    if (!key) {
        return err<Result>(unexpected_child(diagnostics, tokens, forms, child));
    }

    auto const index{std::to_underlying(*key)};
    if (seen.test(index)) {
        return err<Result>(duplicate_property(diagnostics, tokens, forms, child));
    }

    seen.set(index);
    return ok<Result>(*key);
}

}
