#include <ioj/sim/fighters/fighter_entity_data.h>

#include <gtest/gtest.h>

namespace ioj::sim::tests {

TEST(NativeSimulation, FighterEntityBiasPackedDataTest) {
    FighterEntityData source;
    source.add_defaulted(3);
    auto source_columns{source.view()};
    source_columns.entity_ids()[0] = EntityId::from_raw(10);
    source_columns.entity_ids()[1] = EntityId::from_raw(20);
    source_columns.entity_ids()[2] = EntityId::from_raw(30);
    source_columns.integral_biases()[0] = 100u;
    source_columns.integral_biases()[1] = 200u;
    source_columns.integral_biases()[2] = 300u;
    source_columns.float_biases()[0] = 0.1f;
    source_columns.float_biases()[1] = 0.2f;
    source_columns.float_biases()[2] = 0.3f;
    source_columns.target_ids()[0] = EntityId::from_raw(10);
    source_columns.target_ids()[1] = EntityId::from_raw(20);
    source_columns.target_ids()[2] = EntityId::from_raw(30);

    FighterEntityData reordered;
    reordered.append_from(source.slice(2, 1));
    reordered.append_from(source.slice(0, 2));
    auto const reordered_columns{reordered.const_view()};
    EXPECT_EQ(reordered_columns.entity_ids()[0], EntityId::from_raw(30));
    EXPECT_EQ(reordered_columns.integral_biases()[0], 300u);
    EXPECT_FLOAT_EQ(reordered_columns.float_biases()[0], 0.3f);
    EXPECT_EQ(reordered_columns.target_ids()[0], EntityId::from_raw(30));

    reordered.remove_at_swap(0, 1);
    auto const remaining{reordered.const_view()};
    EXPECT_EQ(remaining.entity_ids()[0], EntityId::from_raw(20));
    EXPECT_EQ(remaining.integral_biases()[0], 200u);
    EXPECT_FLOAT_EQ(remaining.float_biases()[0], 0.2f);
    EXPECT_EQ(remaining.target_ids()[0], EntityId::from_raw(20));
}

} // namespace tests
