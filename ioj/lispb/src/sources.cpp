#include <lispb/sources.h>

#include "read_contents.h"
#include <ioj/index_span.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace lispb {

Sources::Sources(lispb::Strings& strings)
    : strings_{strings} {}

auto Sources::add(std::string_view const path, std::string_view const text) -> SourceFileId {
    assert(text.size() <= std::numeric_limits<std::uint32_t>::max());

    assert(paths_.size() < std::numeric_limits<std::uint32_t>::max());
    auto const id{SourceFileId{static_cast<std::uint32_t>(paths_.size())}};
    auto const lines_begin{line_offsets_.size()};
    line_offsets_.push_back(0);
    auto const count{text.size()};

    for (std::size_t index{}; index < count; ++index) {
        if (text[index] == '\n') {
            line_offsets_.push_back(static_cast<std::uint32_t>(index + 1));
        }
    }

    // Retain both arguments before buffer growth can invalidate a caller's source views.
    std::string const path_text{path};
    texts_.push_back(strings_.intern(text));
    paths_.push_back(strings_.intern(path_text));
    lines_.push_back(ioj::IndexSpan::from_half_open(lines_begin, line_offsets_.size()));

    return id;
}

auto Sources::path(SourceFileId const file) const -> std::string_view {
    return strings_.view(paths_.at(file.value));
}

auto Sources::load(Diagnostics& diagnostics,
                   std::filesystem::path const& path,
                   std::string_view const display_path) -> ErrorOr<SourceFileId> {
    using Result = ErrorOr<SourceFileId>;

    std::error_code error;
    auto const absolute{std::filesystem::absolute(path, error).lexically_normal()};
    if (error) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::CannotResolvePath>({}, path.string(), error.message()));
    }

    auto const path_text{absolute.generic_string()};
    auto const displayed{display_path.empty() ? path_text : display_path};
    std::ifstream input{absolute, std::ios::binary};
    if (!input) {
        auto const open_error{errno};
        auto const file{add(displayed, {})};

        return err<Result>(diagnostics.add<DiagnosticKind::CannotOpenLispbSource>(
            {.file = file}, path_text, std::generic_category().message(open_error)));
    }

    auto contents{read_contents(diagnostics, input, absolute)};
    RETURN_IF_ERROR(contents);

    return ok<Result>(add(displayed, *contents));
}

auto Sources::text(SourceFileId const file) const -> std::string_view {
    return strings_.view(text_id(file));
}

auto Sources::text_id(SourceFileId const file) const -> lispb::StringId {
    return texts_.at(file.value);
}

auto Sources::location(SourceSpan const span) const -> SourceLocation {
    if (span.file == SourceFileId{}) {
        return {};
    }

    auto const range{lines_.at(span.file.value)};
    auto const offsets{std::span{line_offsets_}.subspan(range.offset, range.count)};
    auto const found{std::ranges::upper_bound(offsets, span.offset)};
    auto const line{static_cast<std::uint32_t>(found - offsets.begin())};

    return {line, span.offset - offsets[line - 1] + 1, path(span.file)};
}

void Sources::clear() {
    paths_.clear();
    texts_.clear();
    lines_.clear();
    line_offsets_.clear();
}

}
