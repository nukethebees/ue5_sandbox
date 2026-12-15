#pragma once

#include <ioj/levels/identifiers.h>

#include <optional>
#include <string>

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
}
