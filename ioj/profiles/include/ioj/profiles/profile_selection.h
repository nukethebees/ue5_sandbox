#pragma once

#include "ioj/constrained_strings.h"
#include "ioj/s7/record_schema.h"
#include <ioj/profiles/save_version.h>

#include <array>
#include <cstdint>
#include <string_view>
namespace ioj::profiles {
struct ProfileSelection {
    bool operator==(ProfileSelection const&) const = default;
    std::uint32_t version{ioj::profiles::save_version};
    NonEmptyString active_profile_id;
};
} // namespace ioj::profiles
namespace ioj::s7 {
template <>
struct RecordSchema<profiles::ProfileSelection> {
    static constexpr std::string_view tag{"selection"};
    static constexpr std::array<std::string_view, 2> field_names{"version", "active-profile-id"};
};
} // namespace ioj::s7
