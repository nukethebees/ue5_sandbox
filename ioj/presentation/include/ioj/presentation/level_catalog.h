#pragma once

#include <ioj/levels/level_catalog_category.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/s7/sources.h>
#include <ioj/virtual_array.h>

#include <optional>
#include <string>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelListing {
    s7::S7FileIndex source{s7::S7FileIndex::Invalid};
    std::string error;
    std::optional<levels::LevelMetadata> metadata;
    levels::authoring::LevelCatalogCategory category{};
    std::size_t team_count{};
    std::size_t entity_count{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct LevelCatalog {
    std::string error;
    VirtualArray<LevelListing> levels;
};
}
