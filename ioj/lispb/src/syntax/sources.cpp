#include <lispb/syntax/sources.h>

#include "../read_contents.h"
#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/source_location.h>
#include <lispb/syntax/source_span.h>

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <limits>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace lispb {

Sources::Sources(lispb::Strings& strings)
    : strings_{&strings} {}

auto Sources::add(std::string_view const path, std::string_view const text) -> SourceFileId {
    assert(text.size() <= std::numeric_limits<std::uint32_t>::max());
    auto const id{SourceFileId{static_cast<std::uint32_t>(paths_.size())}};
    auto const lines_begin{static_cast<std::uint32_t>(line_offsets_.size())};
    line_offsets_.push_back(0);
    auto const count{text.size()};
    for (std::size_t index{}; index < count; ++index) {
        if (text[index] == '\n') {
            line_offsets_.push_back(static_cast<std::uint32_t>(index + 1));
        }
    }

    // Retain both arguments before buffer growth can invalidate a caller's source views.
    std::string const path_text{path};
    texts_.push_back(strings_->intern_retained(text));
    paths_.push_back(strings_->intern_retained(path_text));
    lines_.push_back({lines_begin, static_cast<std::uint32_t>(line_offsets_.size()) - lines_begin});
    states_.push_back(SourceFileState::current);
    return id;
}

auto Sources::path(SourceFileId const file) const -> std::string_view {
    return strings_->view(path_id(file));
}

auto Sources::filesystem_path(SourceFileId const file) const -> std::filesystem::path {
    auto result{std::filesystem::path{path(file)}};
    return result.make_preferred();
}
auto Sources::load(Diagnostics& diagnostics,
                   std::filesystem::path const& path,
                   std::string_view const display_path) -> ErrorOr<SourceFileId> {
    using Result = ErrorOr<SourceFileId>;

    std::error_code error;
    auto const absolute{std::filesystem::absolute(path, error).lexically_normal()};
    if (error) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::cannot_resolve_path>(
            {}, path.string(), error.message()));
    }
    auto const path_text{absolute.generic_string()};
    std::string const displayed{display_path.empty() ? path_text : display_path};
    auto const key{strings_->intern_retained(path_text)};
    auto const found{loaded_files_.find(key)};
    if (found != loaded_files_.end() && states_[found->second.value] != SourceFileState::stale) {
        return ioj::ok<Result>(found->second);
    }

    std::ifstream input{absolute, std::ios::binary};
    if (!input) {
        auto const open_error{errno};
        auto const file{add(displayed, {})};
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::cannot_open_lispb_source>(
            {.file = file}, path_text, std::generic_category().message(open_error)));
    }
    auto contents{read_contents(diagnostics, input, absolute)};
    if (!contents) {
        return ioj::err<Result>(contents.error());
    }
    auto const& text{*contents};
    if (found != loaded_files_.end() && this->text(found->second) == text) {
        states_[found->second.value] = SourceFileState::current;
        return ioj::ok<Result>(found->second);
    }
    auto const file{add(displayed, text)};
    loaded_files_.insert_or_assign(key, file);
    return ioj::ok<Result>(file);
}

auto Sources::text(SourceFileId const file) const -> std::string_view {
    return strings_->view(text_id(file));
}

auto Sources::overlay(Diagnostics& diagnostics,
                      std::filesystem::path const& path,
                      std::string_view const text) -> ErrorOr<SourceFileId> {
    using Result = ErrorOr<SourceFileId>;
    std::error_code ec;
    auto const absolute{std::filesystem::absolute(path, ec).lexically_normal().generic_string()};
    if (ec) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::cannot_resolve_path>({}, path.string(), ec.message()));
    }
    auto const file{add(absolute, text)};
    auto const key{strings_->find(absolute)};
    states_[file.value] = SourceFileState::overlay;
    loaded_files_.insert_or_assign(key, file);
    return ioj::ok<Result>(file);
}

auto Sources::path_id(SourceFileId const file) const -> lispb::StringId {
    return paths_.at(file.value);
}

auto Sources::text_id(SourceFileId const file) const -> lispb::StringId {
    return texts_.at(file.value);
}

auto Sources::span(SourceFileId const file,
                   std::uint32_t const begin,
                   std::uint32_t const end) const -> SourceSpan {
    assert(begin <= end && end <= text(file).size());
    return {file, begin, end, {}};
}

auto Sources::location(SourceSpan const span) const -> SourceLocation {
    if (span.file.value == 0) {
        return {};
    }

    auto const range{lines_.at(span.file.value)};
    auto const offsets{std::span{line_offsets_}.subspan(range.offset, range.count)};
    auto const found{std::ranges::upper_bound(offsets, span.offset)};
    auto const line{static_cast<std::uint32_t>(found - offsets.begin())};
    return {line, span.offset - offsets[line - 1] + 1, path(span.file)};
}

auto Sources::add_expansion(lispb::StringId const name,
                            SourceSpan const invocation,
                            SourceSpan const definition) -> ExpansionId {
    auto const id{ExpansionId{static_cast<std::uint32_t>(expansion_names_.size())}};
    expansion_names_.push_back(name);
    invocations_.push_back(invocation);
    definitions_.push_back(definition);
    return id;
}

auto Sources::expansion_text(SourceSpan const span) const -> std::string {
    std::string result;
    for (auto id{span.expansion}; id.value != 0; id = invocations_[id.value].expansion) {
        std::format_to(std::back_inserter(result),
                       "\n  macro '{}' defined at {}\n  expanded at {}",
                       strings_->view(expansion_names_[id.value]),
                       format_location(*this, definitions_[id.value]),
                       format_location(*this, invocations_[id.value]));
    }
    return result;
}

void Sources::refresh() {
    for (auto const& [path, file] : loaded_files_) {
        if (states_[file.value] != SourceFileState::overlay) {
            states_[file.value] = SourceFileState::stale;
        }
    }
}

void Sources::clear_expansions() {
    expansion_names_.resize(1);
    invocations_.resize(1);
    definitions_.resize(1);
}

}
