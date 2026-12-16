#include <lispb/syntax/tokens.h>

#include <lispb/strings.h>
#include <lispb/syntax/lexer.h>

#include <cassert>
#include <format>
#include <string>
#include <utility>

namespace lispb {

Tokens::Tokens() {
    clear();
}

void Tokens::clear() {
    integer_literals_.clear();
    float32_literals_.clear();
    float64_literals_.clear();
    reference_names_.clear();
    spellings_.assign(1, {});
    payloads_.assign(1, 0);
    kinds_.assign(1, TokenKind::end);
    texts_.assign(1, {});
    spans_.assign(1, {});
    tags_.assign(1, {});
}

auto Tokens::count() const -> std::uint32_t {
    return static_cast<std::uint32_t>(kinds_.size());
}

auto Tokens::add(Strings& strings,
                 TokenKind const kind,
                 StringId const text,
                 SourceSpan const span,
                 StringId const tag,
                 std::uint32_t payload,
                 WordSpelling spelling) -> TokenId {
    auto const id{TokenId{count()}};
    if ((kind == TokenKind::symbol || kind == TokenKind::string || kind == TokenKind::raw_literal ||
         kind == TokenKind::attribute) &&
        !reference_names_.contains(text)) {
        if (auto name{recognize_reference(strings, text)}) {
            reference_names_.emplace(text, *name);
        }
    }

    if (kind == TokenKind::string) {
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
    assert(id.value > 0 && id.value < kinds_.size());
    return kinds_[id.value];
}

auto Tokens::text_id(TokenId const id) const -> StringId {
    return texts_[id.value];
}

auto Tokens::identifier(TokenId const id) const -> StringId {
    auto const token_kind{kind(id)};
    return token_kind == TokenKind::symbol || token_kind == TokenKind::attribute ? text_id(id)
                                                                                 : StringId{};
}

auto Tokens::text(Strings const& strings, TokenId const id) const -> std::string_view {
    return strings.view(text_id(id));
}

auto Tokens::tag(Strings const& strings, TokenId const id) const -> std::string_view {
    return strings.view(tags_[id.value]);
}

auto Tokens::keyword(TokenId const id) const -> std::optional<LanguageKeyword> {
    switch (kind(id)) {
        case TokenKind::boolean:
            return payload(id) ? LanguageKeyword::true_ : LanguageKeyword::false_;
        case TokenKind::symbol:
        case TokenKind::attribute:
        case TokenKind::string:
        case TokenKind::prefix:
        case TokenKind::raw_literal: {
            auto const value{payload(id)};
            return value ? std::optional{static_cast<LanguageKeyword>(value - 1u)} : std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

auto Tokens::reference_name(TokenId id) const -> ReferenceName const* {
    auto const found{reference_names_.find(text_id(id))};
    return found == reference_names_.end() ? nullptr : &found->second;
}

auto format_float_literal(float value) -> std::string {
    return std::format("{}f32", value);
}
auto format_float_literal(double value) -> std::string {
    auto text{std::format("{}", value)};
    if (text.find_first_of(".eE") == text.npos) {
        text += ".0";
    }
    return text;
}

auto Tokens::scalar_spelling(TokenId id) const -> std::string {
    switch (kind(id)) {
        case TokenKind::integer:
            return to_string(literal_integer(id));
        case TokenKind::boolean:
            return payload(id) ? "true" : "false";
        case TokenKind::float32:
            return format_float_literal(literal_float32(id));
        case TokenKind::float64:
            return format_float_literal(literal_float64(id));
        default:
            std::unreachable();
    }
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

auto Tokens::store_literal(SignedMagnitude value) -> std::uint32_t {
    auto const index{static_cast<std::uint32_t>(integer_literals_.size())};
    integer_literals_.push_back(value);
    return index;
}

}
