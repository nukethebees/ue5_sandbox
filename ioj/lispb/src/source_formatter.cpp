#include <lispb/source_formatter.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_location.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace lispb {
namespace {

namespace fs = std::filesystem;
using View = std::string_view;

struct Config {
    unsigned width{100};
    unsigned indent{2};
};

struct Document {
    lispb::Tokens tokens;
    lispb::Forms forms;
    lispb::HandleRange roots;
};
auto parse_document(Diagnostics& diagnostics, Sources& sources, View path, View text)
    -> ErrorOr<Document> {
    using Result = ErrorOr<Document>;

    Document doc;
    auto file{sources.add(path, text)};
    auto read_forms_result{read_forms(diagnostics, sources, doc.tokens, doc.forms, file)};
    if (!read_forms_result) {
        return ioj::err<Result>(read_forms_result.error());
    }
    doc.roots = (*read_forms_result);
    return ioj::ok<Result>(std::move(doc));
}

auto read(Diagnostics& diagnostics, fs::path const& path) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    std::ifstream input{path, std::ios::binary};
    if (!input) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::cannot_open>(
            {}, path.string(), std::generic_category().message(errno)));
    }
    return ioj::ok<Result>(
        std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}});
}

auto configuration(Diagnostics& diagnostics, Sources& sources) -> ErrorOr<Config> {
    using Result = ErrorOr<Config>;

    Config config;
    fs::path const path{".lispb-format"};
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        if (ec) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::cannot_inspect_path>(
                {}, path.string(), ec.message()));
        }
        return ioj::ok<Result>(config);
    }
    auto read_result{read(diagnostics, path)};
    if (!read_result) {
        return ioj::err<Result>(read_result.error());
    }
    auto parse_document_result{
        parse_document(diagnostics, sources, path.string(), (*std::move(read_result)))};
    if (!parse_document_result) {
        return ioj::err<Result>(parse_document_result.error());
    }
    auto& doc{*parse_document_result};
    if (doc.roots.count != 1) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::lispb_format_requires_one_format_form>({}));
    }
    auto make_result{Fields::make(diagnostics,
                                  sources,
                                  doc.tokens,
                                  doc.forms,
                                  doc.forms.items(doc.roots).front(),
                                  LanguageKeyword::format,
                                  0)};
    if (!make_result) {
        return ioj::err<Result>(make_result.error());
    }
    auto fields{(*std::move(make_result))};
    if (auto error{
            fields.validate(diagnostics, sources, doc.tokens, doc.forms, is_formatter_properties)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    auto number = [&](LanguageKeyword name, unsigned& result) -> DiagnosticId {
        if (auto const id{fields.optional(doc.tokens, doc.forms, name)}) {
            auto const token{doc.forms.token(*id)};
            if (doc.tokens.kind(token) != TokenKind::integer) {
                return diagnostics.add<DiagnosticKind::expected_a_positive_integer>(
                    doc.forms.token_span(doc.tokens, *id));
            }
            auto const value{doc.tokens.literal_integer(token)};
            if (value.negative || value.magnitude == 0 ||
                value.magnitude > std::numeric_limits<unsigned>::max()) {
                return diagnostics.add<DiagnosticKind::expected_a_positive_integer>(
                    doc.forms.token_span(doc.tokens, *id));
            }
            result = static_cast<unsigned>(value.magnitude);
        }
        return {};
    };
    if (auto error{number(LanguageKeyword::line_length, config.width)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    if (auto error{number(LanguageKeyword::indent_width, config.indent)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(config);
}

class Printer {
  public:
    Printer(View source, Config config, View newline)
        : source_{source}
        , config_{config}
        , newline_{newline} {}

    auto print(Tokens const& tokens,
               Forms const& forms,
               lispb::HandleRange roots,
               size_t indent,
               size_t column) -> std::string {
        widths_.resize(forms.count() + 1U);
        column_ = column;
        size_t cursor{};
        for (auto id : forms.items(roots)) {
            auto span{forms.span(tokens, id)};
            trivia(source_.substr(cursor, span.offset - cursor), indent);
            if (cursor != 0 && !at_start()) {
                line();
            }
            pad(indent);
            measure(tokens, forms, id);
            form(tokens, forms, id, indent, 0);
            cursor = span.end_offset;
        }
        trivia(source_.substr(cursor), indent);
        while (out_.ends_with(newline_)) {
            out_.resize(out_.size() - newline_.size());
        }
        return out_;
    }
  private:
    auto at_start() const -> bool { return out_.empty() || out_.back() == '\n'; }
    void append(View text) {
        out_ += text;
        auto const end{text.rfind('\n')};
        column_ = end == View::npos ? column_ + text.size() : text.size() - end - 1;
    }
    void line() { append(newline_); }
    void pad(size_t indent) {
        if (at_start()) {
            out_.append(indent, ' ');
            column_ += indent;
        }
    }
    void trivia(View gap, size_t indent) {
        while (!gap.empty()) {
            auto const semicolon{gap.find(';')};
            auto const whitespace{gap.substr(0, semicolon)};
            auto const breaks{std::ranges::count(whitespace, '\n')};
            if (!out_.empty() && breaks > 0) {
                if (!at_start() && breaks >= 2) {
                    line();
                    line();
                } else if (at_start() || semicolon != View::npos) {
                    line();
                }
            }
            if (semicolon == View::npos) {
                return;
            }
            gap.remove_prefix(semicolon);
            if (at_start()) {
                pad(indent);
            } else {
                append(" ");
            }
            auto const end{gap.find('\n')};
            auto const comment{gap.substr(0, end)};
            append(comment.substr(0, comment.find_last_not_of(" \t\r") + 1));
            line();
            if (end == View::npos) {
                return;
            }
            gap.remove_prefix(end + 1);
        }
    }
    auto reader_prefix(Tokens const& tokens, Forms const& forms, lispb::FormId id) const -> View {
        auto const start{forms.span(tokens, id).offset};
        if (!forms.is_list(tokens, id) || source_[start] == '(') {
            return {};
        }

        auto const end{forms.span(tokens, forms.child(id, 0)).end_offset};
        return source_.substr(start, end - start);
    }

    auto measure(Tokens const& tokens, Forms const& forms, lispb::FormId id) -> size_t {
        auto const span{forms.span(tokens, id)};
        auto const unlimited{static_cast<size_t>(config_.width) + 1};
        size_t width{};
        if (auto const prefix{reader_prefix(tokens, forms, id)}; !prefix.empty()) {
            auto const operand{forms.child(id, 1)};
            auto const start{span.offset + prefix.size()};
            auto const gap{source_.substr(start, forms.span(tokens, operand).offset - start)};
            width = prefix.size() + measure(tokens, forms, operand);
            if (gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                width = unlimited;
            }
        } else if (forms.is_list(tokens, id)) {
            width = 2;
            size_t cursor{span.offset + 1U};
            auto account_gap = [&](size_t end) {
                auto gap{source_.substr(cursor, end - cursor)};
                if (gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                    width = unlimited;
                }
            };
            for (auto child : forms.children(id)) {
                auto child_span{forms.span(tokens, child)};
                account_gap(child_span.offset);
                width =
                    std::min(unlimited,
                             width + measure(tokens, forms, child) + (cursor != span.offset + 1U));
                cursor = child_span.end_offset;
            }
            account_gap(span.end_offset - 1);
        } else {
            auto raw{source_.substr(span.offset, span.end_offset - span.offset)};
            width = raw.contains('\n') ? unlimited : raw.size();
        }
        widths_[id.value] = width;
        return width;
    }
    void compact(Tokens const& tokens, Forms const& forms, lispb::FormId id) {
        if (auto const prefix{reader_prefix(tokens, forms, id)}; !prefix.empty()) {
            append(prefix);
            compact(tokens, forms, forms.child(id, 1));
            return;
        }
        if (!forms.is_list(tokens, id)) {
            auto span{forms.span(tokens, id)};
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }
        append("(");
        auto const children{forms.children(id)};
        for (auto child : children) {
            if (child != children.front()) {
                append(" ");
            }
            compact(tokens, forms, child);
        }
        append(")");
    }
    void form(Tokens const& tokens,
              Forms const& forms,
              lispb::FormId id,
              size_t indent,
              size_t closings) {
        auto const span{forms.span(tokens, id)};
        if (auto const prefix{reader_prefix(tokens, forms, id)}; !prefix.empty()) {
            auto const operand{forms.child(id, 1)};
            auto const start{span.offset + prefix.size()};
            append(prefix);
            trivia(source_.substr(start, forms.span(tokens, operand).offset - start), indent);
            pad(indent);
            form(tokens, forms, operand, indent, closings);
            return;
        }
        if (!forms.is_list(tokens, id)) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }
        if (column_ + widths_[id.value] + closings <= config_.width) {
            compact(tokens, forms, id);
            return;
        }
        append("(");
        size_t cursor{span.offset + 1U};
        auto const import_list{forms.head_keyword(tokens, id) == LanguageKeyword::import_names};
        bool prior_label{};
        auto const children{forms.children(id)};
        for (auto child : children) {
            auto const child_span{forms.span(tokens, child)};
            auto const first{cursor == span.offset + 1U};
            auto const label{tokens.kind(forms.token(child)) == lispb::TokenKind::attribute};
            trivia(source_.substr(cursor, child_span.offset - cursor), indent + config_.indent);
            if (!first && !at_start()) {
                if ((import_list && child != children[1]) ||
                    (!prior_label && (label || forms.is_list(tokens, child) ||
                                      column_ + 1 + widths_[child.value] > config_.width))) {
                    line();
                } else {
                    append(" ");
                }
            }
            pad(indent + config_.indent);
            form(tokens,
                 forms,
                 child,
                 indent + config_.indent,
                 child == children.back() ? closings + 1 : 0);
            cursor = child_span.end_offset;
            prior_label = label;
        }
        trivia(source_.substr(cursor, span.end_offset - 1 - cursor), indent + config_.indent);
        pad(indent);
        append(")");
    }
    View source_;
    Config config_;
    View newline_;
    std::string out_;
    size_t column_{};
    std::vector<size_t> widths_;
};

auto render(Diagnostics& diagnostics,
            Sources& sources,
            View path,
            View source,
            Config config,
            size_t indent,
            size_t column,
            View newline,
            View original = {},
            size_t offset = 0) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto parsed{parse_document(diagnostics, sources, path, source)};
    if (!parsed) {
        if (offset) {
            diagnostics.relocate(
                parsed.error(), sources.add(path, original), static_cast<std::uint32_t>(offset));
        }
        return ioj::err<Result>(parsed.error());
    }
    auto const& doc{*parsed};
    return ioj::ok<Result>(
        Printer{source, config, newline}.print(doc.tokens, doc.forms, doc.roots, indent, column));
}

auto cpp_columns(View text) -> size_t {
    size_t column{};
    for (char c : text) {
        column += c == '\t' ? 4 - column % 4 : 1;
    }
    return column;
}

auto cpp(Diagnostics& diagnostics, Sources& sources, View path, View source, Config config)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    std::string result;
    size_t copied{};
    auto const newline{source.contains("\r\n") ? "\r\n" : "\n"};
    // C++ removes escaped newlines before recognizing preprocessing tokens.
    // Keep byte offsets so raw payloads are always read from the original file.
    std::string joined;
    std::vector<size_t> offsets;
    View tokens{source};
    if (source.contains("\\\n") || source.contains("\\\r\n")) {
        for (size_t pos{}; pos < source.size();) {
            auto const tail{source.substr(pos)};
            if (tail.starts_with("\\\n")) {
                pos += 2;
            } else if (tail.starts_with("\\\r\n")) {
                pos += 3;
            } else {
                offsets.push_back(pos);
                joined.push_back(source[pos++]);
            }
        }
        offsets.push_back(source.size());
        tokens = joined;
    }
    auto physical = [&](size_t index) { return offsets.empty() ? index : offsets[index]; };
    for (size_t i{}; i < tokens.size();) {
        auto rest{tokens.substr(i)};
        if (rest.starts_with("//")) {
            auto end{tokens.find('\n', i)};
            i = end == View::npos ? tokens.size() : end + 1;
            continue;
        }
        if (rest.starts_with("/*")) {
            auto end{tokens.find("*/", i + 2)};
            i = end == View::npos ? tokens.size() : end + 2;
            continue;
        }
        auto const is_identifier = [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
        };
        if (std::isdigit(static_cast<unsigned char>(rest.front())) ||
            (rest.front() == '.' && rest.size() > 1 &&
             std::isdigit(static_cast<unsigned char>(rest[1])))) {
            ++i;
            while (i < tokens.size()) {
                auto c{tokens[i]};
                if (is_identifier(c) || c == '.' ||
                    (c == '\'' && i + 1 < tokens.size() && is_identifier(tokens[i + 1])) ||
                    ((c == '+' || c == '-') && View{"eEpP"}.contains(tokens[i - 1]))) {
                    ++i;
                } else {
                    break;
                }
            }
            continue;
        }
        if (is_identifier(rest.front())) {
            auto begin{i++};
            while (i < tokens.size() && is_identifier(tokens[i])) {
                ++i;
            }
            auto prefix{tokens.substr(begin, i - begin)};
            if (i == tokens.size() || tokens[i] != '"' ||
                (prefix != "R" && prefix != "u8R" && prefix != "uR" && prefix != "UR" &&
                 prefix != "LR")) {
                continue;
            }
            auto const quote_pos{physical(i)};
            auto open{source.find('(', quote_pos + 1)};
            if (open == View::npos || open - quote_pos > 17) {
                continue;
            }
            auto delimiter{source.substr(quote_pos + 1, open - quote_pos - 1)};
            auto closing{std::format("){}\"", delimiter)};
            auto end{source.find(closing, open + 1)};
            if (end == View::npos) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::unterminated_raw_string>({}, path));
            }
            if (delimiter == "lispb") {
                auto payload{source.substr(open + 1, end - open - 1)};
                auto line_start{source.rfind('\n', physical(begin)) + 1};
                auto prefix_text{source.substr(line_start, physical(begin) - line_start)};
                auto indentation{prefix_text.substr(0, prefix_text.find_first_not_of(" \t"))};
                auto const start_column{
                    cpp_columns(source.substr(line_start, open + 1 - line_start))};
                std::string formatted;
                if (!payload.contains('\n')) {
                    auto render_result{render(diagnostics,
                                              sources,
                                              path,
                                              payload,
                                              config,
                                              0,
                                              start_column,
                                              newline,
                                              source,
                                              open + 1)};
                    if (!render_result) {
                        return ioj::err<Result>(render_result.error());
                    }
                    formatted = (*std::move(render_result));
                }
                if (payload.contains('\n') || formatted.contains('\n') ||
                    start_column + formatted.size() + closing.size() > config.width) {
                    auto render_result2{render(diagnostics,
                                               sources,
                                               path,
                                               payload,
                                               config,
                                               cpp_columns(indentation) + config.indent,
                                               0,
                                               newline,
                                               source,
                                               open + 1)};
                    if (!render_result2) {
                        return ioj::err<Result>(render_result2.error());
                    }
                    auto body{(*std::move(render_result2))};
                    formatted = newline;
                    if (!body.empty()) {
                        formatted += body;
                        formatted += newline;
                    }
                    formatted += indentation;
                }
                result += source.substr(copied, open + 1 - copied);
                result += formatted;
                copied = end;
            }
            i = offsets.empty()
                  ? end + closing.size()
                  : static_cast<size_t>(std::ranges::lower_bound(offsets, end + closing.size()) -
                                        offsets.begin());
            continue;
        }
        auto quote{tokens[i++]};
        if (quote == '"' || quote == '\'') {
            while (i < tokens.size()) {
                auto c{tokens[i++]};
                if (c == '\\' && i < tokens.size()) {
                    ++i;
                } else if (c == quote || c == '\n') {
                    break;
                }
            }
        }
    }
    result += source.substr(copied);
    return ioj::ok<Result>(std::move(result));
}
}

auto format_source_file(Diagnostics& diagnostics,
                        Sources& sources,
                        std::filesystem::path const& file) -> DiagnosticId {
    auto config_result{configuration(diagnostics, sources)};
    if (!config_result) {
        return config_result.error();
    }
    auto const config{(*config_result)};
    auto ext{file.extension().string()};
    std::ranges::transform(
        ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::error_code ec;
    auto const regular{fs::is_regular_file(file, ec)};
    if (ec && ec != std::errc::no_such_file_or_directory) {
        return diagnostics.add<DiagnosticKind::cannot_inspect_path>(
            {}, file.string(), ec.message());
    }
    if (!regular ||
        (ext != ".lispb" && ext != ".cpp" && ext != ".h" && ext != ".hpp" && ext != ".cc" &&
         ext != ".cxx" && ext != ".hh" && ext != ".hxx" && ext != ".inl")) {
        return diagnostics.add<DiagnosticKind::missing_or_unsupported_input>({}, file.string());
    }

    auto source_result{read(diagnostics, file)};
    if (!source_result) {
        return source_result.error();
    }
    auto const source{(*std::move(source_result))};
    std::string output;
    if (ext == ".lispb") {
        auto render_result{render(diagnostics, sources, file.string(), source, config, 0, 0, "\n")};
        if (!render_result) {
            return render_result.error();
        }
        output = (*std::move(render_result));
        if (!output.empty()) {
            output += '\n';
        }
    } else {
        auto cpp_result{cpp(diagnostics, sources, file.string(), source, config)};
        if (!cpp_result) {
            return cpp_result.error();
        }
        output = (*std::move(cpp_result));
    }

    if (source != output) {
        std::ofstream stream{file, std::ios::binary};
        stream << output;
        stream.close();
        if (!stream) {
            return diagnostics.add<DiagnosticKind::cannot_write>(
                {}, file.string(), std::generic_category().message(errno));
        }
    }
    return {};
}
}
