#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace lispb {

struct RecordFieldPath {
    // Empty for a direct field. Otherwise the leaf is accessed through this packed member.
    RecordMemberId storage;
    RecordMemberId member;
};

enum class ArgumentKind : std::uint8_t { excluded, required, optional };

struct RecordArgument : RecordFieldPath {
    SchemaInitializer default_value;
    ArgumentKind kind{};
    std::uint8_t allows_none{};
};

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;

struct ReaderRequirements {
    std::vector<std::size_t> checked;
    std::uint8_t projected{};
    std::uint8_t construct{};
    std::uint8_t allows_none{};
    auto needs_reader() const -> bool { return construct || allows_none || !checked.empty(); }
};

}
