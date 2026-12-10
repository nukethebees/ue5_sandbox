#include <lispb/syntax/lexer.h>

#include <ioj/ascii.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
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
auto classify_name(std::string_view text) -> WordSpelling {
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
    return word;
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
            TokenKind::prefix, text, span(begin), {}, static_cast<std::uint32_t>(keyword)));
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
        emit(TokenKind::raw_literal, text, begin, tag);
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
        auto const keyword{try_parse_serialized_language_keyword(spelling)};
        auto word{classify_name(spelling)};
        if (word.generated_name()) {
            fail(begin, "lispb_gensym_ is reserved for generated symbols");
        }
        if (keyword) {
            word.set_macro_name(false);
        }
        std::optional<double> alternate_decimal;
        auto literal = [&](TokenKind kind, std::uint32_t payload) {
            auto id{syntax_.add_token(kind, text, span(begin), {}, payload, word)};
            if (alternate_decimal) {
                syntax_.store_alternate_decimal(id, *alternate_decimal);
            }
        };
        if (keyword) {
            literal(TokenKind::keyword, static_cast<std::uint32_t>(*keyword));
            return;
        }
        auto invalid = [&](std::string_view message) {
            literal(TokenKind::invalid_number, syntax_.strings().intern(message).value);
        };
        auto digits{syntax_.strings().view(text)};
        if (digits == "true" || digits == "false") {
            literal(TokenKind::boolean, digits == "true");
            return;
        }
        if (digits.empty() ||
            !((digits.front() >= '0' && digits.front() <= '9') || digits.front() == '-' ||
              digits.front() == '+' || digits.front() == '.')) {
            literal(TokenKind::symbol, 0);
            return;
        }
        word.set_minus_sign(digits.starts_with('-'));
        word.set_plus_sign(digits.starts_with('+'));
        auto const negative{word.minus_sign()};
        if (negative || digits.starts_with('+')) {
            digits.remove_prefix(1);
        }
        word.set_starts_number(
            !digits.empty() &&
            (digits.front() == '.' || (digits.front() >= '0' && digits.front() <= '9')));
        word.set_single_suffix(digits.contains('.') && digits.ends_with('f'));
        word.set_decimal_exponent(digits.find_first_of("eE") != digits.npos);
        if (word.single_suffix()) {
            digits.remove_suffix(1);
            float n{};
            auto const [end,
                        error]{std::from_chars(digits.data(), digits.data() + digits.size(), n)};
            if (error != std::errc{} || end != digits.data() + digits.size() || !std::isfinite(n) ||
                digits.starts_with('-')) {
                invalid("expected a finite single-precision float");
                return;
            }
            literal(TokenKind::single, syntax_.store_literal(negative ? -n : n));
            return;
        }
        if (digits.contains('.')) {
            double n{};
            auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), n);
            if (ec != std::errc{} || end != digits.data() + digits.size() || !std::isfinite(n) ||
                n < 0 || digits.starts_with('-')) {
                invalid("expected a finite float");
                return;
            }
            literal(TokenKind::floating, syntax_.store_literal(negative ? -n : n));
            return;
        }
        auto const decimal_digits{digits};
        int base{10};
        if (digits.starts_with("0x") || digits.starts_with("0X")) {
            base = 16;
            digits.remove_prefix(2);
        } else if (digits.starts_with('0')) {
            base = 8;
        }
        std::uint64_t magnitude{};
        auto [end, ec] =
            std::from_chars(digits.data(), digits.data() + digits.size(), magnitude, base);
        auto const complete{ec == std::errc{} && end == digits.data() + digits.size()};
        word.set_decimal_integer(complete && (base == 10 || decimal_digits == "0"));
        word.set_unsigned_digits(
            !word.minus_sign() && !word.plus_sign() && !decimal_digits.empty() &&
            decimal_digits.find_first_not_of("0123456789") == decimal_digits.npos);
        if (!word.decimal_integer() && base != 16 && word.starts_number()) {
            double decimal{};
            auto const limit{decimal_digits.data() + decimal_digits.size()};
            auto const [position, error]{std::from_chars(decimal_digits.data(), limit, decimal)};
            if (position == limit && error == std::errc{} && std::isfinite(decimal)) {
                alternate_decimal = negative ? -decimal : decimal;
            }
        }
        if (ec == std::errc::result_out_of_range) {
            invalid("integer literal out of range");
            return;
        }
        if (ec != std::errc{} || end != digits.data() + digits.size()) {
            invalid("expected an integer or decimal-point float");
            return;
        }
        literal(TokenKind::integer,
                syntax_.store_literal(SignedMagnitude::from_parts(negative, magnitude)));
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
            emit(kind, text, begin);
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
