#include <lispb/syntax/fields.h>

#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/syntax.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace lispb {
Fields::Fields(Syntax const& syntax,
               FormId form,
               LanguageKeyword const expected_keyword,
               std::size_t const positionals,
               bool const allow_references)
    : syntax_{syntax}
    , form_{form} {
    if (syntax_.head_keyword(form) != expected_keyword) {
        syntax_.fail(syntax_.token_span(form),
                     std::format("expected '{}' form", to_serialized_string(expected_keyword)));
    }
    if (syntax_.children(form).size() < positionals + 1) {
        syntax_.fail(syntax_.token_span(form),
                     std::format("'{}' requires {} positional value{}",
                                 to_serialized_string(expected_keyword),
                                 positionals,
                                 positionals == 1 ? "" : "s"));
    }

    auto const count{syntax_.children(form).size()};
    for (std::size_t index{positionals + 1}; index < count;) {
        auto const child{syntax_.children(form)[index]};
        if (syntax_.kind(child) == TokenKind::attribute) {
            if (index + 1 >= count ||
                syntax_.kind(syntax_.children(form)[index + 1]) == TokenKind::attribute) {
                syntax_.fail(syntax_.token_span(child),
                             std::format("property ':{}' requires a value", syntax_.text(child)));
            }
            if (std::ranges::any_of(property_indices_, [&](auto previous) {
                    return syntax_.identifier(syntax_.child(form_, previous)) ==
                           syntax_.identifier(child);
                })) {
                syntax_.fail(syntax_.token_span(child),
                             std::format("duplicate property ':{}'", syntax_.text(child)));
            }
            property_indices_.push_back(static_cast<std::uint32_t>(index));
            index += 2;
            continue;
        }
        if (!syntax_.is_list(child) && !(allow_references && syntax_.reference_name(child))) {
            syntax_.fail(syntax_.token_span(child), "expected a property or nested declaration");
        }
        declarations_.push_back(child);
        ++index;
    }
}

auto Fields::positional(std::size_t const index) const -> FormId {
    return syntax_.child(form_, index + 1);
}

auto Fields::optional(LanguageKeyword const name) const -> std::optional<FormId> {
    for (auto const index : property_indices_) {
        if (syntax_.keyword(syntax_.child(form_, index)) == name) {
            return syntax_.child(form_, index + 1);
        }
    }
    return std::nullopt;
}

auto Fields::required(LanguageKeyword const name) const -> FormId {
    auto const value{optional(name)};
    if (!value.has_value()) {
        syntax_.fail(syntax_.token_span(form_),
                     std::format("missing required property ':{}'", to_serialized_string(name)));
    }
    return *value;
}

auto Fields::declarations() const -> std::span<FormId const> {
    return declarations_;
}

void Fields::validate(bool (*properties)(LanguageKeyword) noexcept,
                      bool (*declarations)(LanguageKeyword) noexcept) const {
    for (auto const index : property_indices_) {
        auto const property{syntax_.child(form_, index)};
        auto const keyword{syntax_.keyword(property)};
        if (!keyword || !properties || !properties(*keyword)) {
            syntax_.fail(syntax_.token_span(property),
                         std::format("unknown property ':{}'", syntax_.text(property)));
        }
    }

    for (auto const id : declarations_) {
        auto const declaration{id};
        if (!syntax_.is_list(declaration) && syntax_.reference_name(declaration)) {
            continue;
        }
        auto const head{syntax_.head(declaration)};
        if (head.empty()) {
            syntax_.fail(syntax_.token_span(declaration),
                         "nested declaration must begin with a symbol");
        }
        auto const keyword{syntax_.head_keyword(declaration)};
        if (!keyword || !declarations || !declarations(*keyword)) {
            syntax_.fail(syntax_.token_span(declaration),
                         std::format("unexpected nested declaration '{}'", head));
        }
    }
}

} // namespace lispb
