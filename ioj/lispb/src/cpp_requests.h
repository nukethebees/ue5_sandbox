#pragma once
#include <ioj/virtual_array.h>

#include <lispb/indices.h>
#include <lispb/source_span.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {
auto module_include_path(std::string_view header) noexcept -> std::string;

struct FileOptions {
    StringId header;
    StringId namespace_name;
    std::vector<StringId> prelude_lines;
    std::vector<StringId> epilogue_lines;
};

struct Mapping {
    StringId spelling;
    StringId header;
    SourceSpan span;
    std::size_t alignment{};
};

struct HeaderRequest {
    FileOptions file;
    std::vector<TypeId> declarations;
};

struct Requests {
    std::map<TypeId, Mapping> mappings;
    ioj::VirtualArray<HeaderRequest> headers;
    ioj::VirtualArray<TypeId> post_targets;
    ioj::VirtualArray<StringId> post_fragments;
};
}
