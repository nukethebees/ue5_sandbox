#pragma once
#include <lispb/indices.h>
#include <lispb/schema_indices.h>
#include <lispb/source_span.h>

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {
auto module_include_path(std::string_view header) -> std::string;

struct FileOptions {
    StringId name;
    StringId header;
    StringId source;
    StringId namespace_name;
    std::vector<StringId> prelude_lines;
    std::vector<StringId> epilogue_lines;
};

struct Mapping {
    StringId spelling;
    StringId header;
    SourceSpan span;
};

struct HeaderRequest {
    FileOptions file;
    std::vector<TypeId> declarations;
};

struct Requests {
    std::map<TypeId, Mapping> mappings;
    std::vector<HeaderRequest> headers;
    std::vector<TypeId> post_targets;
    std::vector<StringId> post_fragments;
};
}
