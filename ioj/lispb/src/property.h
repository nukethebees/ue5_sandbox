#pragma once

#include <ioj/enum_traits.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/tokens.h>

#include <bitset>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {

using KeywordMask = std::bitset<std::to_underlying(ioj::enum_max<LanguageKeyword>) + 1u>;

inline auto operands(Diagnostics& diagnostics,
                     Tokens const& tokens,
                     Forms const& forms,
                     FormId form,
                     LanguageKeyword kind,
                     std::size_t required) -> ErrorOr<std::span<FormId const>> {
    using Result = ErrorOr<std::span<FormId const>>;
    auto const args{forms.children(form).subspan(1)};
    if (args.size() < required) {
        return err<Result>(diagnostics.add<DiagnosticKind::PositionalCount>(
            forms.token_span(tokens, form), kind, required));
    }

    return ok<Result>(args);
}

inline auto keyword(Diagnostics& diagnostics,
                    Tokens const& tokens,
                    Forms const& forms,
                    FormId form,
                    std::string_view purpose,
                    bool (*allowed)(LanguageKeyword) noexcept) -> ErrorOr<LanguageKeyword> {
    using Result = ErrorOr<LanguageKeyword>;

    auto spelling{forms.text_id(diagnostics, tokens, form, purpose)};
    RETURN_IF_ERROR(spelling);
    if (auto const value{tokens.keyword(forms.token(form))}; value && allowed(*value)) {
        return ok<Result>(*value);
    }

    return err<Result>(diagnostics.add<DiagnosticKind::UnknownKeyword>(
        forms.token_span(tokens, form), purpose, *spelling));
}

inline auto string_list(Diagnostics& diagnostics,
                        Tokens const& tokens,
                        Forms const& forms,
                        FormId form,
                        LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const purpose{to_serialized_string(key)};
    if (form.kind() != FormKind::List) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::MustBeAList>(forms.token_span(tokens, form), purpose));
    }

    auto const children{forms.children(form)};
    std::vector<StringId> result;
    result.reserve(children.size());

    auto const identifiers{key == LanguageKeyword::Groups ||
                           key == LanguageKeyword::ContiguousGroups};
    for (auto const child : children) {
        ASSIGN_OR_RETURN(result.emplace_back(),
                         identifiers ? forms.identifier(diagnostics, tokens, child, purpose)
                                     : forms.text_id(diagnostics, tokens, child, purpose));
    }

    return ok<Result>(std::move(result));
}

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
