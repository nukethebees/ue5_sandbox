#pragma once

#include "ioj/profiles/profile_metadata.h"
#include "ioj/profiles/score_record.h"
#include "ioj/s7/record_schema.h"
#include <ioj/profiles/save_version.h>

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>
namespace ioj::profiles {
struct ProfileSnapshot {
    bool operator==(ProfileSnapshot const&) const = default;
    std::uint32_t version{ioj::profiles::save_version};
    ProfileMetadata metadata;
    std::vector<ioj::profiles::ScoreRecord> score_records{};
};
} // namespace ioj::profiles
namespace ioj::s7 {
template <>
struct RecordSchema<profiles::ProfileSnapshot> {
    static constexpr std::string_view tag{"profile"};
    static constexpr std::array<std::string_view, 3> field_names{
        "version", "metadata", "score-records"};
};
} // namespace ioj::s7
