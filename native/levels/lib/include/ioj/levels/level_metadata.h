#pragma once

#include <ioj/levels/identifiers.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ioj::levels {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelMetadata {
    auto initial_game_arena_bytes(std::size_t default_bytes) const -> std::size_t {
        return initial_game_arena_mib == 0 ? default_bytes
                                           : std::size_t{initial_game_arena_mib} * 1024 * 1024;
    }

    LevelId id{};
    std::string title{};
    std::string description{};
    std::optional<float> par_time_seconds{};
    std::uint32_t initial_game_arena_mib{};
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
