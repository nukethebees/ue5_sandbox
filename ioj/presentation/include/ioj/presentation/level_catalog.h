#pragma once

#include <ioj/levels/level_catalog_category.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/virtual_array.h>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelListing {
    levels::LevelMetadata metadata;
    levels::authoring::LevelCatalogCategory category{};
    std::size_t team_count{};
    std::size_t entity_count{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct LevelCatalog {
    VirtualArray<LevelListing> levels;
};
}
