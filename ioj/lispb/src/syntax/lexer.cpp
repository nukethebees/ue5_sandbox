#include <lispb/syntax/lexer.h>

#include <ioj/ascii.h>

#include <lispb/diagnostics.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reference_name.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/token_range.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace lispb {
auto recognize_reference(Strings& strings, StringId text) -> std::optional<ReferenceName> {
    auto const word{strings.view(text)};
    if (!word.starts_with('@')) {
        return std::nullopt;
    }
    auto const size{static_cast<std::uint32_t>(word.size())};
    auto const separator{word.find('/')};
    auto const spelling{strings.slice(text, 1, size - 1)};
    if (separator == word.npos) {
        return ReferenceName{spelling, {}, spelling};
    }
    auto const split{static_cast<std::uint32_t>(separator)};
    return ReferenceName{spelling,
                         strings.slice(text, 1, split - 1),
                         strings.slice(text, split + 1, size - split - 1)};
}
auto classify_word(std::string_view text) -> WordClassification {
    auto const keyword{try_parse_serialized_language_keyword(text)};
    WordSpelling word{};
    word.set_generated_name(text.starts_with("lispb_gensym_"));
    word.set_macro_name(!text.empty() && std::islower(static_cast<unsigned char>(text.front())) &&
                        std::ranges::all_of(text, [](unsigned char ch) {
                            return std::isalnum(ch) || ch == '_' || ch == '-';
                        }));
    auto const qualified{is_qualified_identifier_spelling(text)};
    word.set_identifier(qualified && !text.contains("::"));
    word.set_qualified_identifier(qualified);
    return {word, keyword ? static_cast<std::uint32_t>(*keyword) + 1u : 0u};
}

namespace {
class Lexer {
  public:
    Lexer(Sources const& sources, SourceFileId const file)
        : file_{file}
        , source_{sources.text_id(file)}
        , length_{static_cast<std::uint32_t>(sources.text(file).size())} {}

    auto lex(Sources& sources, Tokens& tokens) -> TokenRange {
        auto& strings{sources.strings()};
        auto const first{tokens.count()};

        while (true) {
            skip_trivia(strings);
            auto const begin{index_};
            if (at_end()) {
                emit(strings, tokens, TokenKind::end, {}, begin);
                return {first, tokens.count() - first};
            }

            if (lex_raw_literal(sources, tokens)) {
                continue;
            }

            auto const character{peek(strings)};
            if (character == '\'' || character == '`' || character == ',') {
                ++index_;
                if (character == ',' && !at_end() && peek(strings) == '@') {
                    ++index_;
                    emit_prefix(strings, tokens, LanguageKeyword::unquote_splicing, begin);
                    continue;
                }
                auto const keyword{character == '\''  ? LanguageKeyword::quote
                                   : character == '`' ? LanguageKeyword::quasiquote
                                                      : LanguageKeyword::unquote};
                emit_prefix(strings, tokens, keyword, begin);
                continue;
            }

            if (character == '(' || character == ')') {
                auto const kind{character == '(' ? TokenKind::left_parenthesis
                                                 : TokenKind::right_parenthesis};
                ++index_;
                emit(strings, tokens, kind, slice(strings, begin, index_), begin);
            } else if (character == '"') {
                lex_string(sources, tokens);
            } else if (character == ':' && peek_next(strings) != ':') {
                ++index_;
                lex_atom(sources, tokens, TokenKind::attribute, begin);
            } else {
                lex_atom(sources, tokens, TokenKind::symbol, begin);
            }
        }
    }
  private:
    [[nodiscard]] auto source(Strings const& strings) const -> std::string_view {
        return strings.view(source_);
    }

    [[nodiscard]] auto span(std::uint32_t const begin) const -> SourceSpan {
        return {file_, begin, index_, {}};
    }

    [[nodiscard]] auto at_end() const -> bool { return index_ == length_; }
    [[nodiscard]] auto peek(Strings const& strings) const -> char {
        return at_end() ? '\0' : source(strings)[index_];
    }
    [[nodiscard]] auto peek_next(Strings const& strings) const -> char {
        return index_ + 1 >= length_ ? '\0' : source(strings)[index_ + 1];
    }

    [[nodiscard]] auto slice(Strings& strings, std::uint32_t const begin, std::uint32_t const end)
        -> lispb::StringId {
        return strings.slice(source_, begin, end - begin);
    }

    void emit_prefix(Strings& strings,
                     Tokens& tokens,
                     LanguageKeyword keyword,
                     std::uint32_t begin) {
        auto text{strings.intern(to_serialized_string(keyword))};
        static_cast<void>(tokens.add(strings,
                                     TokenKind::prefix,
                                     text,
                                     span(begin),
                                     {},
                                     static_cast<std::uint32_t>(keyword) + 1u));
    }

    void emit(Strings& strings,
              Tokens& tokens,
              TokenKind const kind,
              lispb::StringId const text,
              std::uint32_t const begin,
              lispb::StringId const tag = {}) {
        static_cast<void>(tokens.add(strings, kind, text, span(begin), tag));
    }

    [[noreturn]] void
        fail(Sources const& sources, std::uint32_t const begin, std::string const& message) const {
        sources.diagnostics().fail(sources, span(begin), message);
    }

    static auto is_delimiter(char const value) -> bool {
        return value == '\0' || value == '(' || value == ')' || value == '"' || value == ';' ||
               std::isspace(static_cast<unsigned char>(value)) != 0;
    }

    static auto is_tag_start(char const value) -> bool { return value >= 'a' && value <= 'z'; }

    auto lex_raw_literal(Sources& sources, Tokens& tokens) -> bool {
        auto& strings{sources.strings()};
        if (peek(strings) != '#' || index_ + 1 >= length_ || !is_tag_start(peek_next(strings))) {
            return false;
        }

        auto tag_end{index_ + 2};
        while (tag_end < length_ && ioj::is_lowercase_symbol_character(source(strings)[tag_end])) {
            ++tag_end;
        }
        if (tag_end >= length_ || source(strings)[tag_end] != '{') {
            return false;
        }

        auto const begin{index_};
        auto const tag{strings.intern(slice(strings, begin + 1, tag_end))};
        auto const closing{std::format("}}{}#", strings.view(tag))};
        index_ = tag_end + 1;
        auto const payload_start{index_};
        auto const closing_start{source(strings).find(closing, payload_start)};
        if (closing_start == std::string_view::npos) {
            fail(sources,
                 begin,
                 std::format("unterminated raw literal '#{}{{'; expected '{}'",
                             strings.view(tag),
                             closing));
        }

        auto const text{slice(strings, payload_start, static_cast<std::uint32_t>(closing_start))};
        index_ = static_cast<std::uint32_t>(closing_start + closing.size());
        auto const word{classify_word(strings.view(tag))};
        static_cast<void>(tokens.add(
            strings, TokenKind::raw_literal, text, span(begin), tag, word.keyword_payload));
        return true;
    }

    void skip_trivia(Strings const& strings) {
        while (!at_end()) {
            auto const character{peek(strings)};
            if (std::isspace(static_cast<unsigned char>(character)) != 0) {
                ++index_;
            } else if (character == ';') {
                while (!at_end() && peek(strings) != '\n') {
                    ++index_;
                }
            } else {
                return;
            }
        }
    }

    void emit_word(Sources& sources, Tokens& tokens, StringId text, std::uint32_t begin) {
        auto& strings{sources.strings()};
        auto const spelling{strings.view(text)};
        auto word{classify_word(spelling)};
        if (word.keyword_payload != 0) {
            auto const keyword{static_cast<LanguageKeyword>(word.keyword_payload - 1u)};
            if (keyword == LanguageKeyword::true_ || keyword == LanguageKeyword::false_) {
                static_cast<void>(tokens.add(strings,
                                             TokenKind::boolean,
                                             text,
                                             span(begin),
                                             {},
                                             keyword == LanguageKeyword::true_));
                return;
            }
            if (is_reserved_macro_name(keyword)) {
                word.spelling.set_macro_name(false);
            }
            static_cast<void>(tokens.add(strings,
                                         TokenKind::symbol,
                                         text,
                                         span(begin),
                                         {},
                                         word.keyword_payload,
                                         word.spelling));
            return;
        }

        auto digits{spelling};
        auto const negative{digits.starts_with('-')};
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
        }
        if (!digits.empty() && std::string_view{"0123456789.+-"}.contains(digits.front())) {
            emit_number(sources, tokens, text, begin, digits, negative);
            return;
        }

        if (word.spelling.generated_name()) {
            fail(sources, begin, "lispb_gensym_ is reserved for generated symbols");
        }
        static_cast<void>(
            tokens.add(strings, TokenKind::symbol, text, span(begin), {}, 0, word.spelling));
    }

    void emit_number(Sources& sources,
                     Tokens& tokens,
                     StringId text,
                     std::uint32_t begin,
                     std::string_view digits,
                     bool negative) {
        auto& strings{sources.strings()};
        if (digits.starts_with('+') || digits.starts_with('-')) {
            fail(sources, begin, "invalid numeric literal");
        }

        int base{10};
        if (digits.starts_with("0x") || digits.starts_with("0X")) {
            base = 16;
            digits.remove_prefix(2);
        } else if (digits.starts_with("0b") || digits.starts_with("0B")) {
            base = 2;
            digits.remove_prefix(2);
        }

        auto const emit_literal = [&](TokenKind kind, auto value) {
            static_cast<void>(
                tokens.add(strings, kind, text, span(begin), {}, tokens.store_literal(value)));
        };
        auto const float32{base == 10 && digits.ends_with("f32")};
        auto const float64{base == 10 && digits.ends_with("f64")};
        if (float32 || float64 || (base == 10 && digits.find_first_of(".eE") != digits.npos)) {
            if (float32 || float64) {
                digits.remove_suffix(3);
            }
            auto const parse = [&](TokenKind kind, auto value) {
                auto const limit{digits.data() + digits.size()};
                auto const [end, error]{std::from_chars(digits.data(), limit, value)};
                if (error == std::errc::result_out_of_range) {
                    fail(sources,
                         begin,
                         kind == TokenKind::float32 ? "float32 literal out of range"
                                                    : "float64 literal out of range");
                }
                if (error != std::errc{} || end != limit || !std::isfinite(value)) {
                    fail(sources, begin, "invalid floating-point literal");
                }
                emit_literal(kind, negative ? -value : value);
            };
            if (float32) {
                parse(TokenKind::float32, float{});
            } else {
                parse(TokenKind::float64, double{});
            }
            return;
        }

        std::uint64_t magnitude{};
        auto const limit{digits.data() + digits.size()};
        auto const [end, error]{std::from_chars(digits.data(), limit, magnitude, base)};
        if (error == std::errc::result_out_of_range) {
            fail(sources, begin, "integer literal out of range");
        }
        if (error != std::errc{} || end != limit) {
            fail(sources, begin, "invalid integer literal");
        }
        emit_literal(TokenKind::integer, SignedMagnitude::from_parts(negative, magnitude));
    }

    void lex_atom(Sources& sources,
                  Tokens& tokens,
                  TokenKind const kind,
                  std::uint32_t const begin) {
        auto& strings{sources.strings()};
        auto const text_begin{index_};
        while (!is_delimiter(peek(strings))) {
            ++index_;
        }
        if (index_ == text_begin) {
            fail(sources, text_begin, std::format("unexpected character '{}'", peek(strings)));
        }
        auto const text{slice(strings, text_begin, index_)};
        if (kind == TokenKind::symbol) {
            emit_word(sources, tokens, text, begin);
        } else {
            auto const word{classify_word(strings.view(text))};
            static_cast<void>(
                tokens.add(strings, kind, text, span(begin), {}, word.keyword_payload));
        }
    }

    void lex_string(Sources& sources, Tokens& tokens) {
        auto& strings{sources.strings()};
        auto const begin{index_++};
        auto const text_begin{index_};
        auto chunk_begin{index_};
        std::string decoded;
        bool escaped{};
        while (!at_end() && peek(strings) != '"') {
            auto value{source(strings)[index_++]};
            if (value == '\n') {
                fail(sources, begin, "unterminated text literal");
            }
            if (value != '\\') {
                continue;
            }

            escaped = true;
            decoded.append(source(strings).substr(chunk_begin, index_ - chunk_begin - 1));
            if (at_end()) {
                fail(sources, begin, "unterminated text literal");
            }
            value = source(strings)[index_++];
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
                    fail(sources, index_, "unsupported text escape");
            }
            chunk_begin = index_;
        }
        if (at_end()) {
            fail(sources, begin, "unterminated text literal");
        }

        lispb::StringId text;
        if (escaped) {
            decoded.append(source(strings).substr(chunk_begin, index_ - chunk_begin));
            text = strings.intern(decoded);
        } else {
            text = slice(strings, text_begin, index_);
        }
        ++index_;
        emit(strings, tokens, TokenKind::string, text, begin);
    }

    SourceFileId file_;
    lispb::StringId source_;
    std::uint32_t length_{};
    std::uint32_t index_{};
};

} // namespace

auto lex(Sources& sources, Tokens& tokens, SourceFileId const file) -> TokenRange {
    return Lexer{sources, file}.lex(sources, tokens);
}

} // namespace lispb
