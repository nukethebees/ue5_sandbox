#pragma once

#include <cstdint>
namespace lispb {

struct ArtifactId {
    std::uint32_t value{};

    auto index() const -> std::uint32_t { return value; }
    auto operator==(ArtifactId const&) const -> bool = default;
};

}
