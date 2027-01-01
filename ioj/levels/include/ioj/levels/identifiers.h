#pragma once

#include <ioj/string_id.h>

#include <compare>
#include <functional>
#include <string>
#include <utility>

namespace ioj::levels {
struct LevelId {
    LevelId() = default;
    explicit LevelId(std::string text)
        : value{std::move(text)} {}

    auto operator<=>(LevelId const&) const = default;

    [[nodiscard]] auto empty() const noexcept -> bool { return value.empty(); }

    std::string value{};
};
struct EntityId {
    auto operator<=>(EntityId const&) const = default;

    [[nodiscard]] auto empty() const noexcept -> bool { return value == StringId{}; }

    StringId value{};
};
}

namespace std {
template <>
struct hash<ioj::levels::LevelId> {
    auto operator()(ioj::levels::LevelId const& id) const noexcept -> size_t {
        return hash<string>{}(id.value);
    }
};
}
