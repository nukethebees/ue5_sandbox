#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_indices.h>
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

struct SettingsRequest {
    FileOptions file;
    SourceSpan span;
    TypeId storage;
    StringId export_specifier;
    std::vector<SettingCategoryId> categories;
    std::vector<SettingId> settings;
};

struct Requests {
    std::map<TypeId, Mapping> mappings;
    std::vector<HeaderRequest> headers;
    std::vector<SettingsRequest> settings;
};
}
