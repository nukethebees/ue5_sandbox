#include <lispb/lexer.h>

#include <ioj/ascii.h>
#include <ioj/index_span.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/signed_magnitude.h>
#include <lispb/source_span.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace lispb {

auto classify_word(std::string_view text) -> WordClassification {
    auto const keyword{try_parse_serialized_language_keyword(text)};
    WordSpelling word{};
    word.set_logical_identifier(!text.empty() && ioj::islower(text.front()) &&
                                !text.ends_with('-') && !text.contains("--") &&
                                std::ranges::all_of(text, ioj::is_lowercase_symbol_character));
    return {word, keyword ? static_cast<std::uint32_t>(*keyword) + 1u : 0u};
}

namespace {

class Lexer {
  public:
    Lexer(Diagnostics& diagnostics,
          ioj::Strings& strings,
          StringId source,
          Tokens& tokens,
          SourceFileId const file)
        : diagnostics_{diagnostics}
        , strings_{strings}
        , tokens_{tokens}
        , file_{file}
        , source_{source} {}

    auto lex(std::string_view source) -> ErrorOr<TokenSpan> {
        using Result = ErrorOr<TokenSpan>;

        auto const first{tokens_.count()};

        while (true) {
            skip_trivia(source);
            auto const begin{index_};

            if (at_end(source)) {
                emit(TokenKind::End, {}, begin);
                return ok<Result>(TokenSpan::from_half_open(first, tokens_.count()));
            }

            auto lex_raw_literal_result{lex_raw_literal(source)};
            RETURN_IF_ERROR(lex_raw_literal_result);
            if (*lex_raw_literal_result) {
                continue;
            }

            auto const character{peek(source)};
            if (character == '\'' || character == '`' || character == ',') {
                ++index_;
                if (character == ',' && peek(source) == '@') {
                    ++index_;
                    emit_prefix(LanguageKeyword::UnquoteSplicing, begin);
                    continue;
                }

                auto const keyword{character == '\''  ? LanguageKeyword::Quote
                                   : character == '`' ? LanguageKeyword::Quasiquote
                                                      : LanguageKeyword::Unquote};
                emit_prefix(keyword, begin);
                continue;
            }

            if (character == '(' || character == ')') {
                auto const kind{character == '(' ? TokenKind::LeftParenthesis
                                                 : TokenKind::RightParenthesis};
                ++index_;
                emit(kind, slice(begin, index_), begin);
            } else if (character == '"') {
                RETURN_IF_ERROR(lex_string(source));

            } else if (character == ':' && peek_next(source) != ':') {
                ++index_;
                RETURN_IF_ERROR(lex_atom(source, TokenKind::PropertyPrefix, begin));

            } else {
                RETURN_IF_ERROR(lex_atom(source, TokenKind::Symbol, begin));
            }
        }
    }

  private:
    [[nodiscard]] auto span(std::uint32_t const begin) const -> SourceSpan {
        return {file_, begin, index_, {}};
    }

    [[nodiscard]] auto at_end(std::string_view source) const -> bool {
        return index_ == source.size();
    }
    [[nodiscard]] auto peek(std::string_view source) const -> char {
        return at_end(source) ? '\0' : source[index_];
    }
    [[nodiscard]] auto peek_next(std::string_view source) const -> char {
        return index_ + 1 >= source.size() ? '\0' : source[index_ + 1];
    }

    [[nodiscard]] auto slice(std::uint32_t const begin, std::uint32_t const end)
        -> lispb::StringId {
        return strings_.slice(source_, ioj::IndexSpan::from_half_open(begin, end));
    }

    void emit_prefix(LanguageKeyword keyword, std::uint32_t begin) {
        auto text{strings_.intern(to_serialized_string(keyword))};
        static_cast<void>(tokens_.add(strings_,
                                      TokenKind::Prefix,
                                      text,
                                      span(begin),
                                      {},
                                      static_cast<std::uint32_t>(keyword) + 1u));
    }

    void emit(TokenKind const kind,
              lispb::StringId const text,
              std::uint32_t const begin,
              lispb::StringId const tag = {}) {
        static_cast<void>(tokens_.add(strings_, kind, text, span(begin), tag));
    }

    static auto is_delimiter(char const value) -> bool {
        return value == '\0' || value == '(' || value == ')' || value == '"' || value == ';' ||
               std::isspace(static_cast<unsigned char>(value)) != 0;
    }

    static auto is_tag_start(char const value) -> bool { return value >= 'a' && value <= 'z'; }

    auto lex_raw_literal(std::string_view source) -> ErrorOr<bool> {
        using Result = ErrorOr<bool>;

        if (peek(source) != '#' || !is_tag_start(peek_next(source))) {
            return ok<Result>(false);
        }

        auto tag_end{index_ + 2};

        while (tag_end < source.size() && ioj::is_lowercase_symbol_character(source[tag_end])) {
            ++tag_end;
        }

        if (tag_end >= source.size() || source[tag_end] != '{') {
            return ok<Result>(false);
        }

        auto const begin{index_};
        auto const tag{slice(begin + 1, tag_end)};
        ioj::StringDecodeBuffer tag_buffer;
        auto const tag_text{strings_.view(tag, tag_buffer)};
        auto const closing{std::format("}}{}#", tag_text)};

        index_ = tag_end + 1;
        auto const payload_start{index_};
        auto const closing_start{source.find(closing, payload_start)};
        if (closing_start == std::string_view::npos) {
            return err<Result>(diagnostics_.add<DiagnosticKind::UnterminatedRawLiteralExpected>(
                span(begin), tag, closing));
        }

        auto const text{slice(payload_start, static_cast<std::uint32_t>(closing_start))};
        index_ = static_cast<std::uint32_t>(closing_start + closing.size());
        auto const word{classify_word(tag_text)};
        static_cast<void>(tokens_.add(
            strings_, TokenKind::RawLiteral, text, span(begin), tag, word.keyword_payload));

        return ok<Result>(true);
    }

    void skip_trivia(std::string_view source) {
        while (!at_end(source)) {
            auto const character{peek(source)};
            if (std::isspace(static_cast<unsigned char>(character)) != 0) {
                ++index_;
            } else if (character == ';') {
                while (!at_end(source) && peek(source) != '\n') {
                    ++index_;
                }
            } else {
                return;
            }
        }
    }

    auto emit_word(StringId text, std::uint32_t begin) -> DiagnosticId {
        ioj::StringDecodeBuffer buffer;
        auto const spelling{strings_.view(text, buffer)};
        auto digits{spelling};
        auto const negative{digits.starts_with('-')};
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
        }

        if (!digits.empty() && std::string_view{"0123456789.+-"}.contains(digits.front())) {
            return emit_number(text, begin, digits, negative);
        }

        auto const word{classify_word(spelling)};
        if (word.keyword_payload != 0) {
            auto const keyword{static_cast<LanguageKeyword>(word.keyword_payload - 1u)};
            if (keyword == LanguageKeyword::True || keyword == LanguageKeyword::False) {
                static_cast<void>(tokens_.add(strings_,
                                              TokenKind::Boolean,
                                              text,
                                              span(begin),
                                              {},
                                              keyword == LanguageKeyword::True));
                return {};
            }
        }

        static_cast<void>(tokens_.add(strings_,
                                      TokenKind::Symbol,
                                      text,
                                      span(begin),
                                      {},
                                      word.keyword_payload,
                                      word.spelling));
        return {};
    }

    auto emit_number(StringId text, std::uint32_t begin, std::string_view digits, bool negative)
        -> DiagnosticId {
        if (digits.starts_with('+') || digits.starts_with('-')) {
            return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
        }

        int base{10};
        if (digits.starts_with("0x") || digits.starts_with("0X")) {
            base = 16;
            digits.remove_prefix(2);
        } else if (digits.starts_with("0b") || digits.starts_with("0B")) {
            base = 2;
            digits.remove_prefix(2);
        }

        auto const length{digits.size()};
        if (length < 2) {
            return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
        }

        auto const last{digits.back()};
        if (!ioj::isdigit(last)) {
            return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
        }

        auto suffix{length - 2};
        auto width{static_cast<std::uint8_t>(last - '0')};
        if (ioj::isdigit(digits[suffix])) {
            if (suffix == 0 || digits[suffix] == '0') {
                return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
            }

            width = static_cast<std::uint8_t>(10 * (digits[suffix] - '0') + width);
            --suffix;
        }

        auto const suffix_kind{digits[suffix]};
        auto const first{digits.data()};
        auto const limit{first + suffix};
        auto const emit_literal = [&](TokenKind kind, std::uint32_t payload) {
            static_cast<void>(tokens_.add(strings_, kind, text, span(begin), {}, payload));
        };

        if (suffix_kind == 'f' && base == 10 && (width == 32 || width == 64)) {
            auto const parse_number = [&](TokenKind kind, auto value) -> DiagnosticId {
                auto const [end, error]{std::from_chars(first, limit, value)};
                if (error == std::errc::result_out_of_range) {
                    if (kind == TokenKind::Float32) {
                        return diagnostics_.add<DiagnosticKind::Float32LiteralOutOfRange>(
                            span(begin));
                    }

                    return diagnostics_.add<DiagnosticKind::Float64LiteralOutOfRange>(span(begin));
                }

                if (error != std::errc{} || end != limit || !std::isfinite(value)) {
                    return diagnostics_.add<DiagnosticKind::InvalidFloatingPointLiteral>(
                        span(begin));
                }

                emit_literal(kind, tokens_.store_literal(negative ? -value : value));
                return {};
            };

            if (width == 32) {
                return parse_number(TokenKind::Float32, float{});
            }

            return parse_number(TokenKind::Float64, double{});
        }

        if ((suffix_kind != 'i' && suffix_kind != 'u') || !BitWidth::is_valid_value(width)) {
            return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
        }

        std::uint64_t magnitude{};
        auto const [end, error]{std::from_chars(first, limit, magnitude, base)};
        if (end != limit) {
            // A repeated integer suffix is a malformed suffix even if the magnitude overflows.
            std::string_view const trailing{end, limit};
            if (trailing.contains('i') || trailing.contains('u')) {
                return diagnostics_.add<DiagnosticKind::InvalidNumericLiteral>(span(begin));
            }
        }

        if (error == std::errc::result_out_of_range) {
            return diagnostics_.add<DiagnosticKind::IntegerLiteralOutOfRange>(span(begin));
        }

        if (error != std::errc{} || end != limit) {
            return diagnostics_.add<DiagnosticKind::InvalidIntegerLiteral>(span(begin));
        }

        auto const signedness{suffix_kind == 'i'};
        auto const value{SignedMagnitude::from_parts(negative, magnitude)};
        if ((negative && !signedness) || !packed_integer_fits(value, width, signedness)) {
            return diagnostics_.add<DiagnosticKind::IntegerLiteralOutOfRange>(span(begin));
        }

        auto const type{signedness ? TypeId::make_signed_integer(BitWidth{width})
                                   : TypeId::make_unsigned_integer(BitWidth{width})};
        emit_literal(TokenKind::Integer, tokens_.store_literal(value, type));
        return {};
    }

    auto lex_atom(std::string_view source, TokenKind const kind, std::uint32_t const begin)
        -> DiagnosticId {
        auto const text_begin{index_};

        while (!is_delimiter(peek(source))) {
            ++index_;
        }

        if (index_ == text_begin) {
            return diagnostics_.add<DiagnosticKind::UnexpectedCharacter>(span(text_begin),
                                                                         peek(source));
        }

        auto const text{slice(text_begin, index_)};
        if (kind == TokenKind::Symbol) {
            return emit_word(text, begin);
        }

        emit(kind, text, begin);

        return {};
    }

    auto lex_string(std::string_view source) -> DiagnosticId {
        auto const begin{index_++};
        auto const text_begin{index_};
        auto chunk_begin{index_};
        std::string decoded;
        bool escaped{};

        while (!at_end(source) && peek(source) != '"') {
            auto value{source[index_++]};
            if (value == '\n') {
                return diagnostics_.add<DiagnosticKind::UnterminatedTextLiteral>(span(begin));
            }

            if (value != '\\') {
                continue;
            }

            escaped = true;
            decoded.append(source.substr(chunk_begin, index_ - chunk_begin - 1));

            if (at_end(source)) {
                return diagnostics_.add<DiagnosticKind::UnterminatedTextLiteral>(span(begin));
            }

            value = source[index_++];

            switch (value) {
                case '\\':
                case '"':
                    decoded.push_back(value);
                    break;
                case 'n':
                    decoded.push_back('\n');
                    break;
                case 'r':
                    decoded.push_back('\r');
                    break;
                case 't':
                    decoded.push_back('\t');
                    break;
                default:
                    return diagnostics_.add<DiagnosticKind::UnsupportedTextEscape>(span(index_));
            }

            chunk_begin = index_;
        }

        if (at_end(source)) {
            return diagnostics_.add<DiagnosticKind::UnterminatedTextLiteral>(span(begin));
        }

        lispb::StringId text;
        if (escaped) {
            decoded.append(source.substr(chunk_begin, index_ - chunk_begin));
            text = strings_.intern(decoded);
        } else {
            text = slice(text_begin, index_);
        }

        ++index_;
        emit(TokenKind::String, text, begin);

        return {};
    }

    Diagnostics& diagnostics_;
    ioj::Strings& strings_;
    Tokens& tokens_;
    SourceFileId file_;
    lispb::StringId source_;
    std::uint32_t index_{};
};

} // namespace

auto lex(Diagnostics& diagnostics,
         ioj::Strings& strings,
         Sources const& sources,
         Tokens& tokens,
         SourceFileId const file) -> ErrorOr<TokenSpan> {
    ioj::StringDecodeBuffer buffer;
    auto const source{sources.text(file, buffer)};
    return Lexer{diagnostics, strings, sources.text_id(file), tokens, file}.lex(source);
}

} // namespace lispb
