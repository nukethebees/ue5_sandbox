#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reference_name.h>
#include <lispb/syntax/source_span.h>
#include <lispb/token_kind.h>
#include <lispb/word_spelling.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lispb {
class Strings;

auto format_float_literal(float value) -> std::string;
auto format_float_literal(double value) -> std::string;

class Tokens {
  public:
    Tokens();
    void clear();
    [[nodiscard]] auto count() const -> std::uint32_t;
    [[nodiscard]] auto add(Strings& strings,
                           TokenKind kind,
                           StringId text,
                           SourceSpan span,
                           StringId tag = {},
                           std::uint32_t payload = {},
                           WordSpelling spelling = {}) -> TokenId;

    [[nodiscard]] auto kind(TokenId id) const -> TokenKind;
    [[nodiscard]] auto text_id(TokenId id) const -> StringId;
    [[nodiscard]] auto identifier(TokenId id) const -> StringId;
    [[nodiscard]] auto text(Strings const& strings, TokenId id) const -> std::string_view;
    [[nodiscard]] auto tag(Strings const& strings, TokenId id) const -> std::string_view;
    [[nodiscard]] auto span(TokenId id) const -> SourceSpan { return spans_[id.value]; }
    [[nodiscard]] auto keyword(TokenId id) const -> std::optional<LanguageKeyword>;
    [[nodiscard]] auto spelling(TokenId id) const -> WordSpelling { return spellings_[id.value]; }
    [[nodiscard]] auto reference_name(TokenId id) const -> ReferenceName const*;
    [[nodiscard]] auto payload(TokenId id) const -> std::uint32_t { return payloads_[id.value]; }

    [[nodiscard]] auto is_number(TokenId id) const -> bool {
        auto const type{kind(id)};
        return type == TokenKind::integer || type == TokenKind::float32 ||
               type == TokenKind::float64;
    }
    [[nodiscard]] auto scalar_spelling(TokenId id) const -> std::string;
    [[nodiscard]] auto literal_integer(TokenId id) const -> SignedMagnitude {
        return integer_literals_[payload(id)];
    }
    [[nodiscard]] auto literal_float32(TokenId id) const -> float {
        return float32_literals_[payload(id)];
    }
    [[nodiscard]] auto literal_float64(TokenId id) const -> double {
        return float64_literals_[payload(id)];
    }
    auto store_literal(double value) -> std::uint32_t;
    auto store_literal(float value) -> std::uint32_t;
    auto store_literal(SignedMagnitude value) -> std::uint32_t;
  private:
    std::vector<SignedMagnitude> integer_literals_;
    std::vector<float> float32_literals_;
    std::vector<double> float64_literals_;
    std::vector<std::uint32_t> payloads_;
    std::unordered_map<StringId, ReferenceName> reference_names_;
    std::vector<WordSpelling> spellings_;
    std::vector<TokenKind> kinds_;
    std::vector<StringId> texts_;
    std::vector<SourceSpan> spans_;
    std::vector<StringId> tags_;
};

}
