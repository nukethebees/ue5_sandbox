#include <lispb/source_formatter.h>

#include "property.h"
#include <ioj/ascii.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/strings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/reader.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {
namespace source_formatter {
namespace {

using View = std::string_view;

struct Config {
    unsigned width{100};
    unsigned indent{2};
};

auto read_error(Diagnostics& diagnostics, View path, ioj::FileError error) noexcept -> FailureId {
    auto const message{std::format("{} failed (Windows error {})", error.operation, error.code)};
    if (error.operation == "CreateFileA") {
        return diagnostics.add<DiagnosticKind::CannotOpen>({}, path, message);
    }

    return diagnostics.add<DiagnosticKind::CannotReadFile>({}, path, message);
}

auto configuration(Diagnostics& diagnostics,
                   ioj::Strings& strings,
                   Sources& sources,
                   ioj::FileManager& files) noexcept -> ErrorOr<Config> {
    using Result = ErrorOr<Config>;

    Config config;
    constexpr View path{".lispb-format"};
    ioj::FrameArray<char> buffer;
    auto const read_result{files.read(files.register_path(path), buffer)};
    if (!read_result) {
        if (ioj::is_missing(read_result.error())) {
            return ok<Result>(config);
        }

        return err<Result>(read_error(diagnostics, path, read_result.error()));
    }

    Tokens tokens;
    Forms forms{tokens};
    auto const file{sources.add(path, *read_result)};
    auto const parsed{read_forms(diagnostics, strings, sources, tokens, forms, file)};
    RETURN_IF_ERROR(parsed);

    if (parsed->count != 1) {
        return err<Result>(diagnostics.add<DiagnosticKind::LispbFormatRequiresOneFormatForm>({}));
    }

    auto const root{forms.ids(*parsed).front()};
    if (forms.head_keyword(root) != LanguageKeyword::Format) {
        return err<Result>(diagnostics.add<DiagnosticKind::ExpectedForm>(forms.token_span(root),
                                                                         LanguageKeyword::Format));
    }

    auto number = [&](FormId id, unsigned& result) -> DiagnosticId {
        if (id.kind() != FormKind::Integer) {
            return diagnostics.add<DiagnosticKind::ExpectedAPositiveInteger>(forms.token_span(id));
        }

        auto const value{tokens.literal_integer(forms.token(id))};
        if (value.negative || value.magnitude == 0 ||
            value.magnitude > std::numeric_limits<unsigned>::max()) {
            return diagnostics.add<DiagnosticKind::ExpectedAPositiveInteger>(forms.token_span(id));
        }

        result = static_cast<unsigned>(value.magnitude);
        return {};
    };

    KeywordMask seen;
    for (auto child : forms.children(root).subspan(1)) {
        auto key{unique_property(diagnostics, tokens, forms, child, seen)};
        RETURN_IF_ERROR(key);
        auto const operand{forms.children(child)[1]};
        switch (*key) {
            case LanguageKeyword::LineLength:
                RETURN_IF_ERROR(number(operand, config.width));
                break;
            case LanguageKeyword::IndentWidth:
                RETURN_IF_ERROR(number(operand, config.indent));
                break;
            default:
                return err<Result>(unexpected_child(diagnostics, tokens, forms, child));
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

    auto print(Forms const& forms, FormSpan root_form_span, size_t indent, size_t column)
        -> std::string {
        column_ = column;
        size_t cursor{};

        for (auto id : forms.ids(root_form_span)) {
            auto span{forms.span(id)};
            trivia(source_.substr(cursor, span.offset - cursor), indent);

            if (cursor != 0 && !at_start()) {
                line();
            }

            pad(indent);
            measure(forms, id);
            form(forms, id, indent, 0);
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

    auto reader_prefix(Forms const& forms,
                       std::span<FormId const> children,
                       SourceByteOffset start) const -> View {
        if (source_[start] == '(') {
            return {};
        }

        auto const end{source_[start] == ':' ? forms.span(children[1]).offset
                                             : forms.span(children[0]).end_offset};
        return source_.substr(start, end - start);
    }

    auto measure(Forms const& forms, lispb::FormId id) -> size_t {
        auto const span{forms.span(id)};
        auto const unlimited{static_cast<size_t>(config_.width) + 1};
        if (id.is_leaf()) {
            auto const raw{source_.substr(span.offset, span.end_offset - span.offset)};
            return raw.contains('\n') ? unlimited : raw.size();
        }

        size_t width{};
        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(forms, children, span.offset)}; !prefix.empty()) {
            auto const operand{children[1]};
            auto const prefix_size{prefix.size()};
            auto const start{span.offset + prefix_size};
            auto const gap{source_.substr(start, forms.span(operand).offset - start)};
            width = prefix_size + measure(forms, operand);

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
                auto child_span{forms.span(child)};
                account_gap(child_span.offset);
                width = std::min(unlimited,
                                 width + measure(forms, child) + (cursor != span.offset + 1U));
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

    void compact(Forms const& forms, lispb::FormId id) {
        auto const span{forms.span(id)};
        if (id.is_leaf()) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }

        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(forms, children, span.offset)}; !prefix.empty()) {
            append(prefix);
            compact(forms, children[1]);

            return;
        }

        append("(");
        for (auto child : children) {
            if (child != children.front()) {
                append(" ");
            }

            compact(forms, child);
        }

        append(")");
    }

    void form(Forms const& forms, lispb::FormId id, size_t indent, size_t closings) {
        auto const span{forms.span(id)};
        if (id.is_leaf()) {
            append(source_.substr(span.offset, span.end_offset - span.offset));
            return;
        }

        auto const children{forms.children(id)};
        if (auto const prefix{reader_prefix(forms, children, span.offset)}; !prefix.empty()) {
            auto const operand{children[1]};
            append(prefix);
            if (!prefix.starts_with(':')) {
                auto const start{span.offset + prefix.size()};
                trivia(source_.substr(start, forms.span(operand).offset - start), indent);
                pad(indent);
            }

            form(forms, operand, indent, closings);

            return;
        }

        if (column_ + list_widths_[id.index()] + closings <= config_.width) {
            compact(forms, id);
            return;
        }

        append("(");
        size_t cursor{span.offset + 1U};
        auto const import_list{forms.head_keyword(id) == LanguageKeyword::ImportNames};

        for (auto child : children) {
            auto const child_span{forms.span(child)};
            auto const first{cursor == span.offset + 1U};
            trivia(source_.substr(cursor, child_span.offset - cursor), indent + config_.indent);

            if (!first && !at_start()) {
                if ((import_list && child != children[1]) || child.kind() == FormKind::List ||
                    column_ + 1 + measure(forms, child) > config_.width) {
                    line();
                } else {
                    append(" ");
                }
            }

            pad(indent + config_.indent);
            form(
                forms, child, indent + config_.indent, child == children.back() ? closings + 1 : 0);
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
    ioj::FrameArray<size_t> list_widths_;
};

auto render(Diagnostics& diagnostics,
            ioj::Strings& strings,
            Sources& sources,
            View path,
            View payload,
            Config config,
            size_t indent,
            size_t column,
            View newline,
            View source = {},
            size_t offset = 0) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    Tokens tokens;
    Forms forms{tokens};
    auto const file{sources.add(path, payload)};
    auto const parsed{read_forms(diagnostics, strings, sources, tokens, forms, file)};
    if (!parsed) {
        if (offset) {
            diagnostics.relocate(
                parsed.error(), sources.add(path, source), static_cast<std::uint32_t>(offset));
        }

        return err<Result>(parsed.error());
    }

    return ok<Result>(Printer{payload, config, newline}.print(forms, *parsed, indent, column));
}

auto cpp_columns(View text) -> size_t {
    size_t column{};

    for (char c : text) {
        column += c == '\t' ? 4 - column % 4 : 1;
    }

    return column;
}

auto cpp(Diagnostics& diagnostics,
         ioj::Strings& strings,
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
    ioj::FrameArray<size_t> physical_offsets;
    View tokens{source};

    if (source.contains("\\\n") || source.contains("\\\r\n")) {
        auto const source_size{source.size()};
        for (size_t pos{}; pos < source_size;) {
            auto const tail{source.substr(pos)};
            if (tail.starts_with("\\\n")) {
                pos += 2;
            } else if (tail.starts_with("\\\r\n")) {
                pos += 3;
            } else {
                physical_offsets.push_back(pos);
                joined.push_back(source[pos++]);
            }
        }

        physical_offsets.push_back(source_size);
        tokens = joined;
    }

    auto const offsets{physical_offsets.view()};
    auto physical = [&](size_t index) { return offsets.empty() ? index : offsets[index]; };

    auto const token_count{tokens.size()};
    for (size_t i{}; i < token_count;) {
        auto rest{tokens.substr(i)};
        if (rest.starts_with("//")) {
            auto end{tokens.find('\n', i)};
            i = end == View::npos ? token_count : end + 1;
            continue;
        }

        if (rest.starts_with("/*")) {
            auto end{tokens.find("*/", i + 2)};
            i = end == View::npos ? token_count : end + 2;
            continue;
        }

        auto const is_identifier = [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
        };

        if (std::isdigit(static_cast<unsigned char>(rest.front())) ||
            (rest.front() == '.' && rest.size() > 1 &&
             std::isdigit(static_cast<unsigned char>(rest[1])))) {
            ++i;

            while (i < token_count) {
                auto c{tokens[i]};
                if (is_identifier(c) || c == '.' ||
                    (c == '\'' && i + 1 < token_count && is_identifier(tokens[i + 1])) ||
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

            while (i < token_count && is_identifier(tokens[i])) {
                ++i;
            }

            auto prefix{tokens.substr(begin, i - begin)};
            if (i == token_count || tokens[i] != '"' ||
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
            auto const payload_start{open + 1};
            auto end{source.find(closing, payload_start)};
            if (end == View::npos) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::UnterminatedRawString>({}, path));
            }

            auto const closing_size{closing.size()};
            if (delimiter == "lispb") {
                auto const payload{source.substr(payload_start, end - payload_start)};
                auto const multiline{payload.contains('\n')};
                auto const prefix_start{physical(begin)};
                auto line_start{source.rfind('\n', prefix_start) + 1};
                auto prefix_text{source.substr(line_start, prefix_start - line_start)};
                auto indentation{prefix_text.substr(0, prefix_text.find_first_not_of(" \t"))};
                auto const start_column{
                    cpp_columns(source.substr(line_start, payload_start - line_start))};
                std::string formatted;

                if (!multiline) {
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
                                            payload_start));
                }

                if (multiline || formatted.contains('\n') ||
                    start_column + formatted.size() + closing_size > config.width) {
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
                                               payload_start)};
                    RETURN_IF_ERROR(render_result2);
                    auto body{std::move(*render_result2)};
                    formatted = newline;

                    if (!body.empty()) {
                        formatted += body;
                        formatted += newline;
                    }

                    formatted += indentation;
                }

                result += source.substr(copied, payload_start - copied);
                result += formatted;
                copied = end;
            }

            auto const literal_end{end + closing_size};
            i = offsets.empty()
                  ? literal_end
                  : static_cast<size_t>(std::ranges::lower_bound(offsets, literal_end) -
                                        offsets.begin());
            continue;
        }

        auto quote{tokens[i++]};
        if (quote == '"' || quote == '\'') {
            while (i < token_count) {
                auto c{tokens[i++]};
                if (c == '\\' && i < token_count) {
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
} // namespace source_formatter

auto format_source_file(Diagnostics& diagnostics,
                        ioj::Strings& strings,
                        Sources& sources,
                        std::string_view file) noexcept -> DiagnosticId {
    using Result = DiagnosticId;

    ioj::FileManager files;
    auto config_result{source_formatter::configuration(diagnostics, strings, sources, files)};
    RETURN_IF_ERROR(config_result);
    auto const config{*config_result};

    auto const ext{path_extension(file)};
    auto const lispb_file{ioj::equals_ignore_case(ext, ".lispb")};
    constexpr std::string_view cpp_extensions[]{
        ".cpp", ".h", ".hpp", ".cc", ".cxx", ".hh", ".hxx", ".inl"};
    if (!lispb_file && std::ranges::none_of(cpp_extensions, [ext](auto candidate) {
            return ioj::equals_ignore_case(ext, candidate);
        })) {
        return diagnostics.add<DiagnosticKind::MissingOrUnsupportedInput>({}, file);
    }

    ioj::FrameArray<char> buffer;
    auto const id{files.register_path(file)};
    auto const source_result{files.read(id, buffer)};
    if (!source_result) {
        auto const error{source_result.error()};
        if (ioj::is_missing(error)) {
            return diagnostics.add<DiagnosticKind::MissingOrUnsupportedInput>({}, file);
        }
        if (error.operation == "CreateFileA") {
            auto const attributes{files.attributes(id)};
            if (!attributes) {
                auto const inspection{attributes.error()};
                return diagnostics.add<DiagnosticKind::CannotInspectPath>(
                    {},
                    file,
                    std::format(
                        "{} failed (Windows error {})", inspection.operation, inspection.code));
            }
            if (attributes->directory()) {
                return diagnostics.add<DiagnosticKind::MissingOrUnsupportedInput>({}, file);
            }
        }
        return source_formatter::read_error(diagnostics, file, error);
    }

    auto const source{*source_result};
    std::string output;

    if (lispb_file) {
        ASSIGN_OR_RETURN(output,
                         source_formatter::render(
                             diagnostics, strings, sources, file, source, config, 0, 0, "\n"));
        if (!output.empty()) {
            output += '\n';
        }
    } else {
        ASSIGN_OR_RETURN(
            output, source_formatter::cpp(diagnostics, strings, sources, file, source, config));
    }

    if (source != output) {
        if (auto written{files.write(id, output)}; !written) {
            auto const error{written.error()};
            return diagnostics.add<DiagnosticKind::CannotWrite>(
                {}, file, std::format("{} failed (Windows error {})", error.operation, error.code));
        }
    }

    return {};
}
}
