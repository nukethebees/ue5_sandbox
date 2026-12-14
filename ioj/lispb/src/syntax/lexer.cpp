#include <lispb/syntax/lexer.h>

#include <ioj/ascii.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reference_name.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/token_range.h>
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
    bool qualified{};
    while (!text.empty()) {
        auto const split{text.find("::")};
        auto const part{text.substr(0, split)};
        if (part.empty() ||
            !(std::isalpha(static_cast<unsigned char>(part.front())) || part.front() == '_') ||
            !std::ranges::all_of(part,
                                 [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; })) {
            break;
        }
        if (split == text.npos) {
            word.set_identifier(!qualified);
            word.set_qualified_identifier(true);
            break;
        }
        qualified = true;
        text.remove_prefix(split + 2);
    }
    return {word, keyword ? static_cast<std::uint32_t>(*keyword) + 1u : 0u};
}

namespace {
class Lexer {
  public:
    Lexer(Syntax& syntax, SourceFileId const file)
        : syntax_{syntax}
        , file_{file}
        , source_{syntax.sources().text_id(file)}
        , length_{static_cast<std::uint32_t>(syntax.sources().text(file).size())} {}

    auto lex() -> TokenRange {
        auto const first{syntax_.token_count()};
        while (true) {
            skip_trivia();
            auto const begin{index_};
            if (at_end()) {
                emit(TokenKind::end, {}, begin);
                return {first, syntax_.token_count() - first};
            }

            if (lex_raw_literal()) {
                continue;
            }
            if (peek() == '\'' || peek() == '`' || peek() == ',') {
                auto const character{peek()};
                ++index_;
                if (character == ',' && !at_end() && peek() == '@') {
                    ++index_;
                    emit_prefix(LanguageKeyword::unquote_splicing, begin);
                    continue;
                }
                auto const keyword{character == '\''  ? LanguageKeyword::quote
                                   : character == '`' ? LanguageKeyword::quasiquote
                                                      : LanguageKeyword::unquote};
                emit_prefix(keyword, begin);
                continue;
            }
            if (peek() == '(' || peek() == ')') {
                auto const kind{peek() == '(' ? TokenKind::left_parenthesis
                                              : TokenKind::right_parenthesis};
                ++index_;
                emit(kind, slice(begin, index_), begin);
            } else if (peek() == '"') {
                lex_string();
            } else if (peek() == ':' && peek_next() != ':') {
                ++index_;
                lex_atom(TokenKind::attribute, begin);
            } else {
                lex_atom(TokenKind::symbol, begin);
            }
        }
    }
  private:
    [[nodiscard]] auto source() const -> std::string_view {
        return syntax_.strings().view(source_);
    }

    [[nodiscard]] auto span(std::uint32_t const begin) const -> SourceSpan {
        return {file_, begin, index_, {}};
    }

    [[nodiscard]] auto at_end() const -> bool { return index_ == length_; }
    [[nodiscard]] auto peek() const -> char { return at_end() ? '\0' : source()[index_]; }
    [[nodiscard]] auto peek_next() const -> char {
        return index_ + 1 >= length_ ? '\0' : source()[index_ + 1];
    }

    [[nodiscard]] auto slice(std::uint32_t const begin, std::uint32_t const end)
        -> lispb::StringId {
        return syntax_.strings().slice(source_, begin, end - begin);
    }

    void emit_prefix(LanguageKeyword keyword, std::uint32_t begin) {
        auto text{syntax_.strings().intern(to_serialized_string(keyword))};
        static_cast<void>(syntax_.add_token(
            TokenKind::prefix, text, span(begin), {}, static_cast<std::uint32_t>(keyword) + 1u));
    }

    void emit(TokenKind const kind,
              lispb::StringId const text,
              std::uint32_t const begin,
              lispb::StringId const tag = {}) {
        static_cast<void>(syntax_.add_token(kind, text, span(begin), tag));
    }

    [[noreturn]] void fail(std::uint32_t const begin, std::string const& message) const {
        syntax_.sources().diagnostics().fail(syntax_.sources(), span(begin), message);
    }

    static auto is_delimiter(char const value) -> bool {
        return value == '\0' || value == '(' || value == ')' || value == '"' || value == ';' ||
               std::isspace(static_cast<unsigned char>(value)) != 0;
    }

    static auto is_tag_start(char const value) -> bool { return value >= 'a' && value <= 'z'; }

    auto lex_raw_literal() -> bool {
        if (peek() != '#' || index_ + 1 >= length_ || !is_tag_start(peek_next())) {
            return false;
        }

        auto tag_end{index_ + 2};
        while (tag_end < length_ && ioj::is_lowercase_symbol_character(source()[tag_end])) {
            ++tag_end;
        }
        if (tag_end >= length_ || source()[tag_end] != '{') {
            return false;
        }

        auto const begin{index_};
        auto const tag{syntax_.strings().intern(slice(begin + 1, tag_end))};
        auto const closing{std::format("}}{}#", syntax_.strings().view(tag))};
        index_ = tag_end + 1;
        auto const payload_start{index_};
        auto const closing_start{source().find(closing, payload_start)};
        if (closing_start == std::string_view::npos) {
            fail(begin,
                 std::format("unterminated raw literal '#{}{{'; expected '{}'",
                             syntax_.strings().view(tag),
                             closing));
        }

        auto const text{slice(payload_start, static_cast<std::uint32_t>(closing_start))};
        index_ = static_cast<std::uint32_t>(closing_start + closing.size());
        auto const word{classify_word(syntax_.strings().view(tag))};
        static_cast<void>(syntax_.add_token(
            TokenKind::raw_literal, text, span(begin), tag, word.keyword_payload));
        return true;
    }

    void skip_trivia() {
        while (!at_end()) {
            if (std::isspace(static_cast<unsigned char>(peek())) != 0) {
                ++index_;
            } else if (peek() == ';') {
                while (!at_end() && peek() != '\n') {
                    ++index_;
                }
            } else {
                return;
            }
        }
    }

    void emit_word(StringId text, std::uint32_t begin) {
        auto const spelling{syntax_.strings().view(text)};
        auto word{classify_word(spelling)};
        if (word.keyword_payload != 0) {
            auto const keyword{static_cast<LanguageKeyword>(word.keyword_payload - 1u)};
            if (keyword == LanguageKeyword::true_ || keyword == LanguageKeyword::false_) {
                static_cast<void>(syntax_.add_token(
                    TokenKind::boolean, text, span(begin), {}, keyword == LanguageKeyword::true_));
                return;
            }
            if (is_reserved_macro_name(keyword)) {
                word.spelling.set_macro_name(false);
            }
            static_cast<void>(syntax_.add_token(
                TokenKind::symbol, text, span(begin), {}, word.keyword_payload, word.spelling));
            return;
        }

        auto digits{spelling};
        auto const negative{digits.starts_with('-')};
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
        }
        if (!digits.empty() && std::string_view{"0123456789.+-"}.contains(digits.front())) {
            emit_number(text, begin, digits, negative);
            return;
        }

        if (word.spelling.generated_name()) {
            fail(begin, "lispb_gensym_ is reserved for generated symbols");
        }
        static_cast<void>(
            syntax_.add_token(TokenKind::symbol, text, span(begin), {}, 0, word.spelling));
    }

    void emit_number(StringId text, std::uint32_t begin, std::string_view digits, bool negative) {
        if (digits.starts_with('+') || digits.starts_with('-')) {
            fail(begin, "invalid numeric literal");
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
                syntax_.add_token(kind, text, span(begin), {}, syntax_.store_literal(value)));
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
                    fail(begin,
                         kind == TokenKind::float32 ? "float32 literal out of range"
                                                    : "float64 literal out of range");
                }
                if (error != std::errc{} || end != limit || !std::isfinite(value)) {
                    fail(begin, "invalid floating-point literal");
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
            fail(begin, "integer literal out of range");
        }
        if (error != std::errc{} || end != limit) {
            fail(begin, "invalid integer literal");
        }
        emit_literal(TokenKind::integer, SignedMagnitude::from_parts(negative, magnitude));
    }

    void lex_atom(TokenKind const kind, std::uint32_t const begin) {
        auto const text_begin{index_};
        while (!is_delimiter(peek())) {
            ++index_;
        }
        if (index_ == text_begin) {
            fail(text_begin, std::format("unexpected character '{}'", peek()));
        }
        auto const text{slice(text_begin, index_)};
        if (kind == TokenKind::symbol) {
            emit_word(text, begin);
        } else {
            auto const word{classify_word(syntax_.strings().view(text))};
            static_cast<void>(syntax_.add_token(kind, text, span(begin), {}, word.keyword_payload));
        }
    }

    void lex_string() {
        auto const begin{index_++};
        auto const text_begin{index_};
        auto chunk_begin{index_};
        std::string decoded;
        bool escaped{};
        while (!at_end() && peek() != '"') {
            auto value{source()[index_++]};
            if (value == '\n') {
                fail(begin, "unterminated text literal");
            }
            if (value != '\\') {
                continue;
            }

            escaped = true;
            decoded.append(source().substr(chunk_begin, index_ - chunk_begin - 1));
            if (at_end()) {
                fail(begin, "unterminated text literal");
            }
            value = source()[index_++];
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
                    fail(index_, "unsupported text escape");
            }
            chunk_begin = index_;
        }
        if (at_end()) {
            fail(begin, "unterminated text literal");
        }

        lispb::StringId text;
        if (escaped) {
            decoded.append(source().substr(chunk_begin, index_ - chunk_begin));
            text = syntax_.strings().intern(decoded);
        } else {
            text = slice(text_begin, index_);
        }
        ++index_;
        emit(TokenKind::string, text, begin);
    }

    Syntax& syntax_;
    SourceFileId file_;
    lispb::StringId source_;
    std::uint32_t length_{};
    std::uint32_t index_{};
};

} // namespace

auto lex(Syntax& syntax, SourceFileId const file) -> TokenRange {
    return Lexer{syntax, file}.lex();
}

} // namespace lispb
