#pragma once

#include <lispb/indices.h>
#include <lispb/strings.h>
#include <material_gen/MaterialIR.h>

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace material_synth {

template <typename T>
using MaterialResult = std::expected<T, std::string>;

inline constexpr std::uint32_t compiled_material_version{8};

class CompiledMaterial {
  public:
    // The source IDs and all graph strings belong to the supplied pool.
    CompiledMaterial(lispb::Strings strings,
                     lispb::StringId source_path,
                     lispb::StringId source_hash,
                     ValidatedMaterial material);
    CompiledMaterial(CompiledMaterial&&) noexcept = default;
    auto operator=(CompiledMaterial&&) noexcept -> CompiledMaterial& = default;

    auto strings() const -> lispb::Strings const& { return strings_; }
    auto source_path() const -> lispb::StringId { return source_path_; }
    auto source_hash() const -> lispb::StringId { return source_hash_; }
    auto material() const -> ValidatedMaterial const& { return material_; }
  private:
    lispb::Strings strings_;
    lispb::StringId source_path_;
    lispb::StringId source_hash_;
    ValidatedMaterial material_;
};

auto serialize(ValidatedMaterial const& material,
               lispb::Strings const& strings,
               std::string_view source_path,
               std::string_view source_hash) -> MaterialResult<std::vector<std::uint8_t>>;
auto deserialize(std::span<std::uint8_t const> bytes) -> MaterialResult<CompiledMaterial>;

}
