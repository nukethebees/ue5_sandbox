#include <lispb/source_formatter.h>

#include "property.h"
#include "read_contents.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/reader.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <span>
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
    FormSpan root_form_span;
};

auto parse_document(Diagnostics& diagnostics,
                    Strings& strings,
                    Sources& sources,
                    View path,
                    View text) -> ErrorOr<Document> {
    using Result = ErrorOr<Document>;

    Document doc;
    auto file{sources.add(path, text)};
    ASSIGN_OR_RETURN(doc.root_form_span,
                     read_forms(diagnostics, strings, sources, doc.tokens, doc.forms, file));

    return ok<Result>(std::move(doc));
}

auto read(Diagnostics& diagnostics, fs::path const& path) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    std::ifstream input{path, std::ios::binary};
    if (!input) {
        return err<Result>(diagnostics.add<DiagnosticKind::CannotOpen>(
            {}, path.string(), std::generic_category().message(errno)));
    }

    return read_contents(diagnostics, input, path);
}

auto configuration(Diagnostics& diagnostics, Strings& strings, Sources& sources)
    -> ErrorOr<Config> {
    using Result = ErrorOr<Config>;

    Config config;
    fs::path const path{".lispb-format"};
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        if (ec) {
            return err<Result>(diagnostics.add<DiagnosticKind::CannotInspectPath>(
                {}, path.string(), ec.message()));
        }

        return ok<Result>(config);
    }

    auto read_result{read(diagnostics, path)};
    RETURN_IF_ERROR(read_result);

    auto parse_document_result{
        parse_document(diagnostics, strings, sources, path.string(), std::move(*read_result))};
    RETURN_IF_ERROR(parse_document_result);
    auto& doc{*parse_document_result};
    if (doc.root_form_span.count != 1) {
        return err<Result>(diagnostics.add<DiagnosticKind::LispbFormatRequiresOneFormatForm>({}));
    }

    auto const root{doc.forms.ids(doc.root_form_span).front()};
    if (doc.forms.head_keyword(doc.tokens, root) != LanguageKeyword::Format) {
        return err<Result>(diagnostics.add<DiagnosticKind::ExpectedForm>(
            doc.forms.token_span(doc.tokens, root), LanguageKeyword::Format));
    }

    auto number = [&](FormId id, unsigned& result) -> DiagnosticId {
        if (id.kind() != FormKind::Integer) {
            return diagnostics.add<DiagnosticKind::ExpectedAPositiveInteger>(
                doc.forms.token_span(doc.tokens, id));
        }

        auto const value{doc.tokens.literal_integer(doc.forms.token(id))};
        if (value.negative || value.magnitude == 0 ||
            value.magnitude > std::numeric_limits<unsigned>::max()) {
            return diagnostics.add<DiagnosticKind::ExpectedAPositiveInteger>(
                doc.forms.token_span(doc.tokens, id));
        }

        result = static_cast<unsigned>(value.magnitude);
        return {};
    };

    KeywordMask seen;
    for (auto child : doc.forms.children(root).subspan(1)) {
        auto key{unique_property(diagnostics, doc.tokens, doc.forms, child, seen)};
        RETURN_IF_ERROR(key);
        auto const operand{doc.forms.children(child)[1]};
        switch (*key) {
            case LanguageKeyword::LineLength:
                RETURN_IF_ERROR(number(operand, config.width));
                break;
            case LanguageKeyword::IndentWidth:
                RETURN_IF_ERROR(number(operand, config.indent));
                break;
            default:
                return err<Result>(unexpected_child(diagnostics, doc.tokens, doc.forms, child));
        }
    }

    return ok<Result>(config);
}

class Printer {
  public:
    Printer(View source, Config config, View newline)
        : source_{source}
        , config_{config}
        , newline_{newline} {}

    auto print(Tokens const& tokens,
               Forms const& forms,
               FormSpan root_form_span,
               size_t indent,
               size_t column) -> std::string {
        column_ = column;
        size_t cursor{};

        for (auto id : forms.ids(root_form_span)) {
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

    auto reader_prefix(Tokens const& tokens,
                       Forms const& forms,
                       std::span<FormId const> children,
                       SourceByteOffset start) const -> View {
        if (source_[start] == '(') {
            return {};
        }

        auto const end{source_[start] == ':' ? forms.span(tokens, children[1]).offset
                                             : forms.span(tokens, children[0]).end_offset};
        return source_.substr(start, end - start);
    }

    auto measure(Tokens const& tokens, Forms const& forms, lispb::FormId id) -> size_t {
        auto const span{forms.span(tokens, id)};
        auto const unlimited{static_cast<size_t>(config_.width) + 1};
        if (is_leaf(id.kind())) {
            auto const raw{source_.substr(span.offset, span.end_offset - span.offset)};
            return raw.contains('\n') ? unlimited : raw.size();
        }

        size_t width{};
        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(tokens, forms, children, span.offset)};
            !prefix.empty()) {
            auto const operand{children[1]};
            auto const start{span.offset + prefix.size()};
            auto const gap{source_.substr(start, forms.span(tokens, operand).offset - start)};
            width = prefix.size() + measure(tokens, forms, operand);

            if (prefix.contains('\n') || gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                width = unlimited;
            }
        } else {
            width = 2;
            size_t cursor{span.offset + 1U};
            auto account_gap = [&](size_t end) {
                auto gap{source_.substr(cursor, end - cursor)};
                if (gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                    width = unlimited;
                }
            };

            for (auto child : children) {
                auto child_span{forms.span(tokens, child)};
                account_gap(child_span.offset);
                width =
                    std::min(unlimited,
                             width + measure(tokens, forms, child) + (cursor != span.offset + 1U));
                cursor = child_span.end_offset;
            }

            account_gap(span.end_offset - 1);
        }

        auto const index{id.index()};
        if (index >= list_widths_.size()) {
            list_widths_.resize(index + 1);
        }

        list_widths_[index] = width;
        return width;
    }

    void compact(Tokens const& tokens, Forms const& forms, lispb::FormId id) {
        auto const span{forms.span(tokens, id)};
        if (is_leaf(id.kind())) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }

        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(tokens, forms, children, span.offset)};
            !prefix.empty()) {
            append(prefix);
            compact(tokens, forms, children[1]);

            return;
        }

        append("(");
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
        if (is_leaf(id.kind())) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }

        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(tokens, forms, children, span.offset)};
            !prefix.empty()) {
            auto const operand{children[1]};
            append(prefix);
            if (!prefix.starts_with(':')) {
                auto const start{span.offset + prefix.size()};
                trivia(source_.substr(start, forms.span(tokens, operand).offset - start), indent);
                pad(indent);
            }

            form(tokens, forms, operand, indent, closings);

            return;
        }

        if (column_ + list_widths_[id.index()] + closings <= config_.width) {
            compact(tokens, forms, id);
            return;
        }

        append("(");
        size_t cursor{span.offset + 1U};
        auto const import_list{!children.empty() && children.front().kind() == FormKind::Symbol &&
                               tokens.keyword(forms.token(children.front())) ==
                                   LanguageKeyword::ImportNames};

        for (auto child : children) {
            auto const child_span{forms.span(tokens, child)};
            auto const first{cursor == span.offset + 1U};
            trivia(source_.substr(cursor, child_span.offset - cursor), indent + config_.indent);

            if (!first && !at_start()) {
                if ((import_list && child != children[1]) || child.kind() == FormKind::List ||
                    column_ + 1 + measure(tokens, forms, child) > config_.width) {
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
    std::vector<size_t> list_widths_;
};

auto render(Diagnostics& diagnostics,
            Strings& strings,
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

    auto parsed{parse_document(diagnostics, strings, sources, path, source)};
    if (!parsed) {
        if (offset) {
            diagnostics.relocate(
                parsed.error(), sources.add(path, original), static_cast<std::uint32_t>(offset));
        }

        return err<Result>(parsed.error());
    }

    auto const& doc{*parsed};
    return ok<Result>(Printer{source, config, newline}.print(
        doc.tokens, doc.forms, doc.root_form_span, indent, column));
}

auto cpp_columns(View text) -> size_t {
    size_t column{};

    for (char c : text) {
        column += c == '\t' ? 4 - column % 4 : 1;
    }

    return column;
}

auto cpp(Diagnostics& diagnostics,
         Strings& strings,
         Sources& sources,
         View path,
         View source,
         Config config) -> ErrorOr<std::string> {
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
                return err<Result>(
                    diagnostics.add<DiagnosticKind::UnterminatedRawString>({}, path));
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
                    ASSIGN_OR_RETURN(formatted,
                                     render(diagnostics,
                                            strings,
                                            sources,
                                            path,
                                            payload,
                                            config,
                                            0,
                                            start_column,
                                            newline,
                                            source,
                                            open + 1));
                }

                if (payload.contains('\n') || formatted.contains('\n') ||
                    start_column + formatted.size() + closing.size() > config.width) {
                    auto render_result2{render(diagnostics,
                                               strings,
                                               sources,
                                               path,
                                               payload,
                                               config,
                                               cpp_columns(indentation) + config.indent,
                                               0,
                                               newline,
                                               source,
                                               open + 1)};
                    RETURN_IF_ERROR(render_result2);
                    auto body{std::move(*render_result2)};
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
    return ok<Result>(std::move(result));
}
}

auto format_source_file(Diagnostics& diagnostics,
                        Strings& strings,
                        Sources& sources,
                        std::filesystem::path const& file) -> DiagnosticId {
    using Result = DiagnosticId;

    auto config_result{configuration(diagnostics, strings, sources)};
    RETURN_IF_ERROR(config_result);
    auto const config{*config_result};

    auto ext{file.extension().string()};
    std::ranges::transform(
        ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::error_code ec;
    auto const regular{fs::is_regular_file(file, ec)};
    if (ec && ec != std::errc::no_such_file_or_directory) {
        return diagnostics.add<DiagnosticKind::CannotInspectPath>({}, file.string(), ec.message());
    }

    if (!regular ||
        (ext != ".lispb" && ext != ".cpp" && ext != ".h" && ext != ".hpp" && ext != ".cc" &&
         ext != ".cxx" && ext != ".hh" && ext != ".hxx" && ext != ".inl")) {
        return diagnostics.add<DiagnosticKind::MissingOrUnsupportedInput>({}, file.string());
    }

    auto source_result{read(diagnostics, file)};
    RETURN_IF_ERROR(source_result);
    auto const source{std::move(*source_result)};
    std::string output;

    if (ext == ".lispb") {
        ASSIGN_OR_RETURN(
            output,
            render(diagnostics, strings, sources, file.string(), source, config, 0, 0, "\n"));
        if (!output.empty()) {
            output += '\n';
        }
    } else {
        ASSIGN_OR_RETURN(output, cpp(diagnostics, strings, sources, file.string(), source, config));
    }

    if (source != output) {
        std::ofstream stream{file, std::ios::binary};
        stream << output;
        stream.close();
        if (!stream) {
            return diagnostics.add<DiagnosticKind::CannotWrite>(
                {}, file.string(), std::generic_category().message(errno));
        }
    }

    return {};
}
}
