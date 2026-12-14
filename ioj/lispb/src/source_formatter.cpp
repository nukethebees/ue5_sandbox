#include "source_formatter.h"

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_location.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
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
    Document(View path, View text, size_t line_offset = 0, size_t column_offset = 0)
        : file{sources.add(path, text)} {
        try {
            roots = lispb::read_forms(syntax, file);
        } catch (lispb::SourceError const& error) {
            auto location{sources.location(diagnostics.span(error.diagnostic()))};
            throw std::runtime_error{
                std::format("{}:{}:{}: {}",
                            path,
                            location.line + line_offset,
                            location.column + (location.line == 1 ? column_offset : 0),
                            diagnostics.message(error.diagnostic()))};
        }
    }
    Strings strings;
    Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    lispb::SourceFileId file;
    lispb::HandleRange roots;
};

auto read(fs::path const& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        throw std::runtime_error{"cannot open " + path.string()};
    }
    return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

auto configuration() -> Config {
    Config config;
    fs::path const path{".lispb-format"};
    if (!fs::exists(path)) {
        return config;
    }
    Document doc{path.string(), read(path)};
    if (doc.roots.count != 1) {
        throw std::runtime_error{".lispb-format requires one format form"};
    }
    lispb::Fields fields{
        doc.syntax, doc.syntax.forms(doc.roots).front(), LanguageKeyword::format, 0};
    fields.validate(is_formatter_properties);
    auto number = [&](LanguageKeyword name, unsigned& result) {
        if (auto const id{fields.optional(name)}) {
            if (doc.syntax.kind(*id) != TokenKind::integer) {
                doc.syntax.fail(*id, "expected a positive integer");
            }
            auto const value{doc.syntax.literal_integer(*id)};
            if (value.negative || value.magnitude == 0 ||
                value.magnitude > std::numeric_limits<unsigned>::max()) {
                doc.syntax.fail(*id, "expected a positive integer");
            }
            result = static_cast<unsigned>(value.magnitude);
        }
    };
    number(LanguageKeyword::line_length, config.width);
    number(LanguageKeyword::indent_width, config.indent);
    return config;
}

class Printer {
  public:
    Printer(View source, lispb::Syntax const& syntax, Config config, View newline)
        : source_{source}
        , syntax_{syntax}
        , config_{config}
        , newline_{newline} {}

    auto print(lispb::HandleRange roots, size_t indent, size_t column) -> std::string {
        widths_.resize(syntax_.form_count() + 1U);
        column_ = column;
        size_t cursor{};
        for (auto id : syntax_.forms(roots)) {
            auto span{syntax_.span(id)};
            trivia(source_.substr(cursor, span.offset - cursor), indent);
            if (cursor != 0 && !at_start()) {
                line();
            }
            pad(indent);
            measure(id);
            form(id, indent, 0);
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
    auto reader_prefix(lispb::FormId id) const -> View {
        auto const start{syntax_.span(id).offset};
        if (!syntax_.is_list(id) || source_[start] == '(') {
            return {};
        }

        auto const end{syntax_.span(syntax_.child(id, 0)).end_offset};
        return source_.substr(start, end - start);
    }

    auto measure(lispb::FormId id) -> size_t {
        auto const span{syntax_.span(id)};
        auto const unlimited{static_cast<size_t>(config_.width) + 1};
        size_t width{};
        if (auto const prefix{reader_prefix(id)}; !prefix.empty()) {
            auto const operand{syntax_.child(id, 1)};
            auto const start{span.offset + prefix.size()};
            auto const gap{source_.substr(start, syntax_.span(operand).offset - start)};
            width = prefix.size() + measure(operand);
            if (gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                width = unlimited;
            }
        } else if (syntax_.is_list(id)) {
            width = 2;
            size_t cursor{span.offset + 1U};
            auto account_gap = [&](size_t end) {
                auto gap{source_.substr(cursor, end - cursor)};
                if (gap.contains(';') || std::ranges::count(gap, '\n') >= 2) {
                    width = unlimited;
                }
            };
            for (auto child : syntax_.children(id)) {
                auto child_span{syntax_.span(child)};
                account_gap(child_span.offset);
                width = std::min(unlimited, width + measure(child) + (cursor != span.offset + 1U));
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
    void compact(lispb::FormId id) {
        if (auto const prefix{reader_prefix(id)}; !prefix.empty()) {
            append(prefix);
            compact(syntax_.child(id, 1));
            return;
        }
        if (!syntax_.is_list(id)) {
            auto span{syntax_.span(id)};
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }
        append("(");
        auto const children{syntax_.children(id)};
        for (auto child : children) {
            if (child != children.front()) {
                append(" ");
            }
            compact(child);
        }
        append(")");
    }
    void form(lispb::FormId id, size_t indent, size_t closings) {
        auto const span{syntax_.span(id)};
        if (auto const prefix{reader_prefix(id)}; !prefix.empty()) {
            auto const operand{syntax_.child(id, 1)};
            auto const start{span.offset + prefix.size()};
            append(prefix);
            trivia(source_.substr(start, syntax_.span(operand).offset - start), indent);
            pad(indent);
            form(operand, indent, closings);
            return;
        }
        if (!syntax_.is_list(id)) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }
        if (column_ + widths_[id.value] + closings <= config_.width) {
            compact(id);
            return;
        }
        append("(");
        size_t cursor{span.offset + 1U};
        auto const import_list{syntax_.head_keyword(id) == LanguageKeyword::import_names};
        bool prior_label{};
        auto const children{syntax_.children(id)};
        for (auto child : children) {
            auto const child_span{syntax_.span(child)};
            auto const first{cursor == span.offset + 1U};
            auto const label{syntax_.kind(child) == lispb::TokenKind::attribute};
            trivia(source_.substr(cursor, child_span.offset - cursor), indent + config_.indent);
            if (!first && !at_start()) {
                if ((import_list && child != children[1]) ||
                    (!prior_label && (label || syntax_.is_list(child) ||
                                      column_ + 1 + widths_[child.value] > config_.width))) {
                    line();
                } else {
                    append(" ");
                }
            }
            pad(indent + config_.indent);
            form(child, indent + config_.indent, child == children.back() ? closings + 1 : 0);
            cursor = child_span.end_offset;
            prior_label = label;
        }
        trivia(source_.substr(cursor, span.end_offset - 1 - cursor), indent + config_.indent);
        pad(indent);
        append(")");
    }
    View source_;
    lispb::Syntax const& syntax_;
    Config config_;
    View newline_;
    std::string out_;
    size_t column_{};
    std::vector<size_t> widths_;
};

auto render(View path,
            View source,
            Config config,
            size_t indent,
            size_t column,
            View newline,
            size_t line_offset = 0,
            size_t column_offset = 0) -> std::string {
    Document doc{path, source, line_offset, column_offset};
    return Printer{source, doc.syntax, config, newline}.print(doc.roots, indent, column);
}

auto cpp_columns(View text) -> size_t {
    size_t column{};
    for (char c : text) {
        column += c == '\t' ? 4 - column % 4 : 1;
    }
    return column;
}

auto cpp(View path, View source, Config config) -> std::string {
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
                throw std::runtime_error{std::format("{}: unterminated raw string", path)};
            }
            if (delimiter == "lispb") {
                auto payload{source.substr(open + 1, end - open - 1)};
                auto line_start{source.rfind('\n', physical(begin)) + 1};
                auto prefix_text{source.substr(line_start, physical(begin) - line_start)};
                auto indentation{prefix_text.substr(0, prefix_text.find_first_not_of(" \t"))};
                auto const start_column{
                    cpp_columns(source.substr(line_start, open + 1 - line_start))};
                std::string formatted;
                auto const line_offset{
                    static_cast<size_t>(std::ranges::count(source.substr(0, open), '\n'))};
                if (!payload.contains('\n')) {
                    formatted = render(path,
                                       payload,
                                       config,
                                       0,
                                       start_column,
                                       newline,
                                       line_offset,
                                       open + 1 - line_start);
                }
                if (payload.contains('\n') || formatted.contains('\n') ||
                    start_column + formatted.size() + closing.size() > config.width) {
                    auto body{render(path,
                                     payload,
                                     config,
                                     cpp_columns(indentation) + config.indent,
                                     0,
                                     newline,
                                     line_offset,
                                     open + 1 - line_start)};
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
    return result;
}
}

auto format_command(int argc, char const* const* argv) -> int {
    try {
        bool check{};
        View mode{"standalone"};
        fs::path path;
        for (int i{2}; i < argc; ++i) {
            View arg{argv[i]};
            if (arg == "--check" && !check) {
                check = true;
            } else if (path.empty() && mode == "standalone" && (arg == "cpp" || arg == "all") &&
                       i + 1 < argc) {
                mode = arg;
            } else if (path.empty() && !arg.starts_with("--")) {
                path = arg;
            } else {
                throw std::runtime_error{"expected fmt [cpp|all] [--check] <path>"};
            }
        }
        auto const config{configuration()};
        auto extension = [](fs::path const& file) {
            auto ext{file.extension().string()};
            std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return ext;
        };
        auto eligible = [&](fs::path const& file) {
            auto ext{extension(file)};
            if (ext == ".lispb") {
                return mode != "cpp";
            }
            return mode != "standalone" &&
                   (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".cc" ||
                    ext == ".cxx" || ext == ".hh" || ext == ".hxx" || ext == ".inl");
        };
        std::vector<fs::path> paths;
        if (fs::is_directory(path)) {
            for (auto const& entry : fs::recursive_directory_iterator{path}) {
                if (!entry.is_symlink() && entry.is_regular_file() && eligible(entry.path())) {
                    paths.push_back(entry.path());
                }
            }
            std::ranges::sort(paths);
        } else if (fs::is_regular_file(path) && eligible(path)) {
            paths.push_back(path);
        } else {
            throw std::runtime_error{"missing or unsupported input: " + path.string()};
        }
        int status{};
        for (auto const& file : paths) {
            auto source{read(file)};
            std::string output;
            if (extension(file) == ".lispb") {
                output = render(file.string(), source, config, 0, 0, "\n");
                if (!output.empty()) {
                    output += '\n';
                }
            } else {
                output = cpp(file.string(), source, config);
            }
            if (source == output) {
                continue;
            }
            if (check) {
                std::println("{}", file.string());
                status = 1;
            } else {
                std::ofstream stream{file, std::ios::binary};
                stream << output;
                stream.close();
                if (!stream) {
                    throw std::runtime_error{"cannot write " + file.string()};
                }
            }
        }
        return status;
    } catch (std::exception const& error) {
        std::println(stderr, "lispb fmt: {}", error.what());
        return 2;
    }
}
}
