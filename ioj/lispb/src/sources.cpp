#include <lispb/sources.h>

#include <ioj/ascii.h>
#include <ioj/file_manager.h>
#include <ioj/frame_array.h>
#include <ioj/index_span.h>
#include <ioj/strings.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/syntax_indices.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string_view>

namespace lispb {
namespace {
auto next_component(std::string_view& path) noexcept -> std::string_view {
    auto const separator{path.find_first_of("/\\")};
    auto const component{path.substr(0, separator)};
    path.remove_prefix(separator == std::string_view::npos ? path.size() : separator + 1);
    return component;
}

auto source_label(std::string_view path,
                  std::string_view base,
                  ioj::FrameArray<char>& buffer) noexcept -> std::string_view {
    auto const absolute{path};
    if (!base.empty() && ioj::equals_ignore_case(next_component(path), next_component(base))) {
        while (!base.empty() && !path.empty()) {
            auto remaining{path};
            auto parent{base};
            if (!ioj::equals_ignore_case(next_component(remaining), next_component(parent))) {
                break;
            }
            path = remaining;
            base = parent;
        }

        while (!base.empty()) {
            if (!next_component(base).empty()) {
                buffer.add('.');
                buffer.add('.');
                buffer.add('/');
            }
        }
    } else {
        path = absolute;
    }

    for (auto const byte : path) {
        buffer.add(byte == '\\' ? '/' : byte);
    }
    if (buffer.is_empty()) {
        return ".";
    }
    return {buffer.data(), buffer.num()};
}
}

Sources::Sources(ioj::Strings& strings)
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

    texts_.push_back(strings_.intern(text));
    paths_.push_back(strings_.intern(path));
    lines_.push_back(ioj::IndexSpan::from_half_open(lines_begin, line_offsets_.size()));

    return id;
}

auto Sources::path(SourceFileId const file, ioj::StringDecodeBuffer& buffer) const
    -> std::string_view {
    return strings_.view(paths_.at(file.value), buffer);
}

auto Sources::load(Diagnostics& diagnostics,
                   ioj::FileManager const& files,
                   ioj::FileId id,
                   std::string_view path_base) noexcept -> ErrorOr<SourceFileId> {
    using Result = ErrorOr<SourceFileId>;

    ioj::FrameArray<char> label;
    auto const path{files.path(id)};
    auto const displayed{source_label(path, path_base, label)};
    ioj::FrameArray<char> buffer;
    auto const contents{files.read(id, buffer)};
    if (!contents) {
        auto const error{contents.error()};
        auto const message{
            std::format("{} failed (Windows error {})", error.operation, error.code)};
        if (error.operation == "CreateFileA") {
            auto const file{add(displayed, {})};
            ioj::FrameArray<char> full;
            return err<Result>(diagnostics.add<DiagnosticKind::CannotOpenLispbSource>(
                {.file = file}, source_label(path, {}, full), message));
        }

        return err<Result>(diagnostics.add<DiagnosticKind::CannotReadFile>({}, path, message));
    }

    return ok<Result>(add(displayed, *contents));
}

auto Sources::text(SourceFileId const file, ioj::StringDecodeBuffer& buffer) const
    -> std::string_view {
    return strings_.view(text_id(file), buffer);
}

auto Sources::text_id(SourceFileId const file) const -> lispb::StringId {
    return texts_.at(file.value);
}

auto Sources::location(SourceSpan const span, ioj::StringDecodeBuffer& buffer) const
    -> SourceLocation {
    if (span.file == SourceFileId{}) {
        return {};
    }

    auto const range{lines_.at(span.file.value)};
    auto const offsets{std::span{line_offsets_}.subspan(range.offset, range.count)};
    auto const found{std::ranges::upper_bound(offsets, span.offset)};
    auto const line{static_cast<std::uint32_t>(found - offsets.begin())};

    return {line, span.offset - offsets[line - 1] + 1, path(span.file, buffer)};
}

void Sources::clear() {
    paths_.clear();
    texts_.clear();
    lines_.clear();
    line_offsets_.clear();
}

}
