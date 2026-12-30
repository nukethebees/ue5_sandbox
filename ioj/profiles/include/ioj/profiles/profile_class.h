#pragma once

#include <ioj/constrained_strings.h>
#include <ioj/profiles/score_record.h>
#include <ioj/profiles/timestamp.h>
#include <ioj/s7/record_schema.h>
#include <ioj/virtual_array.h>

#include <array>
#include <cstdint>
#include <string_view>
namespace ioj {
struct ProfileClass {
    static constexpr std::uint32_t current_version{2};

    bool operator==(ProfileClass const&) const = default;
    std::uint32_t version{current_version};
    NonEmptyString profile_id;
    NonEmptyString display_name;
    Timestamp created_at{};
    VirtualArray<ScoreRecord> score_records{};
};
} // namespace ioj
namespace ioj::s7 {
template <>
struct RecordSchema<ProfileClass> {
    static constexpr std::string_view tag{"profile"};
    static constexpr std::array<std::string_view, 5> field_names{
        "version", "profile-id", "display-name", "created-at", "score-records"};
};
} // namespace ioj::s7
