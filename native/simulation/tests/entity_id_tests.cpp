#include <ioj/range_fits.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/entity_type.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <type_traits>

namespace ioj::sim::tests {
namespace {
static_assert(EntityId::index_layout.offset == 0);
static_assert(EntityId::index_layout.bits == 24);
static_assert(EntityId::index_layout.value_mask == 0x00ffffffu);
static_assert(EntityId::index_layout.mask == 0x00ffffffu);
static_assert(EntityId::entity_type_layout.offset == 24);
static_assert(EntityId::entity_type_layout.bits == 8);
static_assert(EntityId::entity_type_layout.value_mask == 0x000000ffu);
static_assert(EntityId::entity_type_layout.mask == 0xff000000u);
static_assert((EntityId::index_layout.mask & EntityId::entity_type_layout.mask) == 0);
static_assert((EntityId::index_layout.mask | EntityId::entity_type_layout.mask) == 0xffffffffu);
static_assert(EntityId::invalid_value == 0xffffffffu);
static_assert(sizeof(EntityId) == sizeof(std::uint32_t));
static_assert(std::is_trivially_copyable_v<EntityId>);
static_assert(std::is_standard_layout_v<EntityId>);

constexpr auto zero_player_id{EntityId(0, EntityType::PlayerShip)};
static_assert(zero_player_id.raw_value() == 0);
static_assert(zero_player_id.index() == 0);
static_assert(zero_player_id.entity_type() == EntityType::PlayerShip);
static_assert(zero_player_id.is_valid());

constexpr auto maximum_fighter_id{EntityId(EntityId::index_layout.value_mask, EntityType::Fighter)};
static_assert(maximum_fighter_id.index() == EntityId::index_layout.value_mask);
static_assert(maximum_fighter_id.entity_type() == EntityType::Fighter);

TEST(EntityId, PacksFieldsDirectly) {
    auto const id{EntityId(0x00123456, EntityType::CapitalShip)};
    EXPECT_EQ(id.raw_value(), std::uint32_t{0x02123456});
    EXPECT_EQ(id.index(), std::uint32_t{0x00123456});
    EXPECT_EQ(id.entity_type(), EntityType::CapitalShip);
}

TEST(EntityId, InvalidRepresentationAndDomainArePreserved) {
    EntityId const null_id{};
    EXPECT_FALSE(null_id.is_valid());
    EXPECT_EQ(null_id.raw_value(), std::uint32_t{0xffffffff});

    EXPECT_FALSE(EntityId::from_raw(std::uint32_t{0xffffffff}).is_valid());
}

#ifndef NDEBUG
TEST(EntityId, AssertsWhenConstructionViolatesThePackedDomain) {
    EXPECT_DEATH(
        static_cast<void>(EntityId(EntityId::index_layout.value_mask + 1, EntityType::Turret)), "");
    EXPECT_DEATH(static_cast<void>(EntityId(0, static_cast<EntityType>(enum_count<EntityType>()))),
                 "");
}
#endif

TEST(EntityId, AllocationRangeDetectsExhaustionWithoutWrapping) {
    constexpr auto minimum{EntityId::index_layout.range.min};
    constexpr auto maximum{EntityId::index_layout.range.max};
    EXPECT_TRUE(range_fits(0u, 0u, minimum, maximum));
    EXPECT_TRUE(range_fits(0u, maximum + 1, minimum, maximum));
    EXPECT_TRUE(range_fits(maximum, 1u, minimum, maximum));
    EXPECT_FALSE(range_fits(maximum, 2u, minimum, maximum));
    EXPECT_FALSE(range_fits(maximum + 1, 1u, minimum, maximum));
}
} // namespace
} // namespace ioj::sim::tests
