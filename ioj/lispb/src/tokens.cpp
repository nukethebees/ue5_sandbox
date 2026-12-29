#include <lispb/tokens.h>

#include <ioj/strings.h>

#include <lispb/lexer.h>
#include <lispb/type_id.h>

#include <cassert>
#include <format>
#include <limits>
#include <string>

namespace lispb {

auto Tokens::count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(kinds_.size());
}

auto Tokens::add(ioj::Strings const& strings,
                 TokenKind const kind,
                 StringId const text,
                 SourceSpan const span,
                 StringId const tag,
                 std::uint32_t payload,
                 WordSpelling spelling) -> TokenId {
    assert(kinds_.size() < std::numeric_limits<std::uint32_t>::max());
    auto const id{TokenId{count()}};

    if (kind == TokenKind::String ||
        (kind == TokenKind::Symbol && !spelling.logical_identifier() && !payload)) {
        auto const word{classify_word(strings.view(text))};
        spelling = word.spelling;
        payload = word.keyword_payload;
    }

    spellings_.push_back(spelling);
    payloads_.push_back(payload);
    kinds_.push_back(kind);
    texts_.push_back(text);
    spans_.push_back(span);
    tags_.push_back(tag);

    return id;
}

auto Tokens::kind(TokenId const id) const -> TokenKind {
    assert(id.value < kinds_.size());
    return kinds_[id.value];
}

auto Tokens::text_id(TokenId const id) const -> StringId {
    return texts_[id.value];
}

auto Tokens::text(ioj::Strings const& strings, TokenId const id) const -> std::string_view {
    return strings.view(text_id(id));
}

auto Tokens::tag(ioj::Strings const& strings, TokenId const id) const -> std::string_view {
    return strings.view(tags_[id.value]);
}

auto Tokens::keyword(TokenId const id) const -> std::optional<LanguageKeyword> {
    switch (kind(id)) {
        case TokenKind::Boolean:
            return payload(id) ? LanguageKeyword::True : LanguageKeyword::False;
        case TokenKind::Symbol:
        case TokenKind::String:
        case TokenKind::Prefix:
        case TokenKind::RawLiteral: {
            auto const value{payload(id)};
            return value ? std::optional{static_cast<LanguageKeyword>(value - 1u)} : std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

auto format_float_literal(float value) -> std::string {
    return std::format("{}f32", value);
}

auto format_float_literal(double value) -> std::string {
    return std::format("{}f64", value);
}

auto Tokens::store_literal(double value) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(float64_literals_.size())};
    float64_literals_.push_back(value);

    return index;
}

auto Tokens::store_literal(float value) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(float32_literals_.size())};
    float32_literals_.push_back(value);

    return index;
}

auto Tokens::store_literal(SignedMagnitude value, TypeId type) -> std::uint32_t {
    assert(is_fundamental_integer(type.kind()));
    auto const count{integer_literals_.size()};
    assert(count == integer_types_.size());
    auto const index{static_cast<std::uint32_t>(count)};
    integer_literals_.push_back(value);
    integer_types_.push_back(type);

    return index;
}

}
