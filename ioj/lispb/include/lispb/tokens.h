#pragma once

#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/type_id.h>
#include <lispb/word_spelling.h>

#include <cstdint>
#include <optional>
#include <string>

namespace lispb {

auto format_float_literal(float value) -> std::string;
auto format_float_literal(double value) -> std::string;

class Tokens {
  public:
    [[nodiscard]] auto count() const -> std::uint32_t;
    [[nodiscard]] auto add(ioj::Strings const& strings,
                           TokenKind kind,
                           StringId text,
                           SourceSpan span,
                           StringId tag = {},
                           std::uint32_t payload = {},
                           WordSpelling spelling = {}) -> TokenId;

    [[nodiscard]] auto kind(TokenId id) const -> TokenKind;
    [[nodiscard]] auto text_id(TokenId id) const -> StringId;
    [[nodiscard]] auto tag_id(TokenId id) const -> StringId;
    [[nodiscard]] auto span(TokenId id) const -> SourceSpan { return spans_[id.value]; }
    [[nodiscard]] auto keyword(TokenId id) const -> std::optional<LanguageKeyword>;
    [[nodiscard]] auto spelling(TokenId id) const -> WordSpelling { return spellings_[id.value]; }
    [[nodiscard]] auto payload(TokenId id) const -> std::uint32_t { return payloads_[id.value]; }

    [[nodiscard]] auto literal_integer(TokenId id) const -> SignedMagnitude {
        return integer_literals_[payload(id)];
    }

    [[nodiscard]] auto literal_integer_type(TokenId id) const -> TypeId {
        return integer_types_[payload(id)];
    }

    [[nodiscard]] auto literal_float32(TokenId id) const -> float {
        return float32_literals_[payload(id)];
    }

    [[nodiscard]] auto literal_float64(TokenId id) const -> double {
        return float64_literals_[payload(id)];
    }

    auto store_literal(double value) -> std::uint32_t;
    auto store_literal(float value) -> std::uint32_t;
    auto store_literal(SignedMagnitude value, TypeId type) -> std::uint32_t;

  private:
    ioj::VirtualArray<SignedMagnitude> integer_literals_;
    ioj::VirtualArray<TypeId> integer_types_;
    ioj::VirtualArray<float> float32_literals_;
    ioj::VirtualArray<double> float64_literals_;
    ioj::VirtualArray<std::uint32_t> payloads_;

    ioj::VirtualArray<WordSpelling> spellings_;

    ioj::VirtualArray<TokenKind> kinds_;
    ioj::VirtualArray<StringId> texts_;
    ioj::VirtualArray<SourceSpan> spans_;
    ioj::VirtualArray<StringId> tags_;
};

}
