#pragma once

#include "ioj/constrained_strings.h"
#include "ioj/profiles/timestamp.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <string_view>
namespace ioj::profiles {
struct ProfileMetadata {
    bool operator==(ProfileMetadata const&) const = default;
    NonEmptyString profile_id;
    NonEmptyString display_name;
    Timestamp created_at{};
};
} // namespace ioj::profiles
namespace ioj::s7 {
template <>
struct RecordSchema<profiles::ProfileMetadata> {
    static constexpr std::string_view tag{"profile-metadata"};
    static constexpr std::array<std::string_view, 3> field_names{
        "profile-id", "display-name", "created-at"};
};
} // namespace ioj::s7
