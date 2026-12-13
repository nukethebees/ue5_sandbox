#pragma once

#include <ioj/levels/identifiers.h>

#include <optional>
#include <string>
#include <string_view>

namespace ioj::levels {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelMetadata {
    LevelId id{};
    std::string title{};
    std::string description{};
    std::optional<float> par_time_seconds{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelMetadataView {
    std::string_view id;
    std::string_view title;
    std::string_view description;
    std::optional<float> par_time_seconds;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
inline auto view(LevelMetadata const& value) -> LevelMetadataView {
    return {value.id.value, value.title, value.description, value.par_time_seconds};
}
}
