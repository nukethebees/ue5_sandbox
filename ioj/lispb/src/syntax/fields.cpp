#include <lispb/syntax/fields.h>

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

namespace lispb {
Fields::Fields(Sources const& sources,
               Tokens const& tokens,
               Forms const& forms,
               FormId form,
               LanguageKeyword const expected_keyword,
               std::size_t const positionals,
               bool const allow_references)
    : form_{form} {
    if (forms.head_keyword(tokens, form) != expected_keyword) {
        forms.fail(sources,
                   tokens,
                   form,
                   std::format("expected '{}' form", to_serialized_string(expected_keyword)));
    }
    auto const children{forms.children(form)};
    if (children.size() < positionals + 1) {
        forms.fail(sources,
                   tokens,
                   form,
                   std::format("'{}' requires {} positional value{}",
                               to_serialized_string(expected_keyword),
                               positionals,
                               positionals == 1 ? "" : "s"));
    }

    auto const count{children.size()};
    for (std::size_t index{positionals + 1}; index < count;) {
        auto const child{children[index]};
        auto const token{forms.token(child)};
        if (tokens.kind(token) == TokenKind::attribute) {
            if (index + 1 >= count ||
                tokens.kind(forms.token(children[index + 1])) == TokenKind::attribute) {
                forms.fail(sources,
                           tokens,
                           child,
                           std::format("property ':{}' requires a value",
                                       tokens.text(sources.strings(), token)));
            }
            if (std::ranges::any_of(property_indices_, [&](auto previous) {
                    return tokens.identifier(forms.token(children[previous])) ==
                           tokens.identifier(token);
                })) {
                forms.fail(
                    sources,
                    tokens,
                    child,
                    std::format("duplicate property ':{}'", tokens.text(sources.strings(), token)));
            }
            property_indices_.push_back(static_cast<std::uint32_t>(index));
            index += 2;
            continue;
        }
        if (!forms.is_list(tokens, child) && !(allow_references && tokens.reference_name(token))) {
            forms.fail(sources, tokens, child, "expected a property or nested declaration");
        }
        declarations_.push_back(child);
        ++index;
    }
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

auto Fields::required(Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      LanguageKeyword const name) const -> FormId {
    auto const value{optional(tokens, forms, name)};
    if (!value.has_value()) {
        forms.fail(sources,
                   tokens,
                   form_,
                   std::format("missing required property ':{}'", to_serialized_string(name)));
    }
    return *value;
}

auto Fields::declarations() const -> std::span<FormId const> {
    return declarations_;
}

void Fields::validate(Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      bool (*properties)(LanguageKeyword) noexcept,
                      bool (*declarations)(LanguageKeyword) noexcept) const {
    for (auto const index : property_indices_) {
        auto const property{forms.child(form_, index)};
        auto const keyword{tokens.keyword(forms.token(property))};
        if (!keyword || !properties || !properties(*keyword)) {
            forms.fail(sources,
                       tokens,
                       property,
                       std::format("unknown property ':{}'",
                                   tokens.text(sources.strings(), forms.token(property))));
        }
    }

    for (auto const id : declarations_) {
        auto const declaration{id};
        if (!forms.is_list(tokens, declaration) &&
            tokens.reference_name(forms.token(declaration))) {
            continue;
        }
        auto const head{forms.head(sources.strings(), tokens, declaration)};
        if (head.empty()) {
            forms.fail(sources, tokens, declaration, "nested declaration must begin with a symbol");
        }
        auto const keyword{forms.head_keyword(tokens, declaration)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            forms.fail(sources,
                       tokens,
                       declaration,
                       std::format("unexpected nested declaration '{}'", head));
        }
    }
}

} // namespace lispb
