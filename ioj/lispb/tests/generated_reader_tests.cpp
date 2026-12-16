#include <ioj/expected.h>
#include <ioj/s7/interpreter.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>
#include <Mixed_reader.h>
#include <NestedSettings_reader.h>
#include <ReaderDependency_reader.h>
#include <Records_reader.h>

#include <type_traits>

namespace lispb::tests {
using namespace ioj::s7;
using namespace codegen_compile_fixture;
using ioj::testing::structurally_equal;

template <typename T>
auto read_source(std::string_view const source) -> ReadResult<T> {
    Interpreter interpreter;
    auto ast{interpreter.evaluate_ast(source)};
    if (!ast) {
        return ioj::err<ReadResult<T>>(std::move(ast.error()));
    }
    return read<T>(Reader{*ast}, ast->root, "record");
}

TEST(GeneratedS7Reader, OwningScalarChecksDomainBeforeConstructionAndFieldConstraints) {
    auto const valid{read_source<ScalarSettings>("#(:scalar 42)")};
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->health.value(), 42);
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar -1)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar 256)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar 101)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar 9)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar 91)"));
}

TEST(GeneratedS7Reader, ReadsCompleteConstrainedRecords) {
    auto result{read_source<RangeSettings>("#(:ranges #(:range 20 30) #f)")};
    ASSERT_TRUE(result);
    EXPECT_PRED_FORMAT2(structurally_equal, (RangeValue{20, 30}), result->range.ref());
    EXPECT_FALSE(result->enabled);
    auto invalid{read_source<RangeSettings>("#(:ranges #(:range 30 20) #f)")};
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().front().node_path, "record.range");
    EXPECT_EQ(invalid.error().front().message, "Expected minimum <= maximum");
}

auto read_record_source(std::string_view const source) -> ReadResult<ReadableRecord> {
    return read_source<ReadableRecord>(source);
}

TEST(GeneratedS7Reader, ReadsEmptyRecursiveAndCrossModuleRecords) {
    EXPECT_EQ(*read_source<ReaderEnum>("'MixedCase"), ReaderEnum::Mixed);
    EXPECT_EQ(*read_source<ReaderEnum>("'mixedcase"), ReaderEnum::Mixed);
    EXPECT_TRUE(read_source<EmptyReadable>("#(:empty)"));
    EXPECT_FALSE(read_source<EmptyReadable>("#(:empty 1)"));
    auto const recursive{
        read_source<RecursiveReadable>("#(:recursive (#(:recursive (#(:recursive ())))))")};
    ASSERT_TRUE(recursive);
    RecursiveReadable const expected{{RecursiveReadable{{RecursiveReadable{}}}}};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, *recursive);
    auto const dependency{read_source<ReaderDependency>(R"(#(:dependent #(:child "nested" 2)))")};
    ASSERT_TRUE(dependency);
    EXPECT_PRED_FORMAT2(structurally_equal,
                        (ReadableChild{.name = *ioj::NonEmptyString::try_make("nested")}),
                        dependency->child);
}

TEST(GeneratedS7Reader, ExcludedNativeFieldsOccupyNoSerializedSlot) {
    auto const result{read_source<WeaponSettings>("#(:weapon 23 7.5)")};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->damage, 23);
    EXPECT_EQ(result->turn_rate, 7.5f);
    EXPECT_EQ(result->asset_distance, 9.f);
    EXPECT_FALSE(read_source<WeaponSettings>("#(:weapon 23 7.5 9)"));
}

TEST(GeneratedS7Reader, PreservesExactIntegerBounds) {
    auto const minimum{read_source<BoundedInteger>("#(:integer -9223372036854775808)")};
    ASSERT_TRUE(minimum);
    EXPECT_EQ(minimum->value, std::numeric_limits<std::int64_t>::min());
    auto const maximum{read_source<BoundedInteger>("#(:integer 9223372036854775806)")};
    ASSERT_TRUE(maximum);
    EXPECT_EQ(maximum->value, std::numeric_limits<std::int64_t>::max() - 1);
    EXPECT_FALSE(read_source<BoundedInteger>("#(:integer 9223372036854775807)"));
}

TEST(GeneratedS7Reader, ComposesRecordsContainersEnumsAndConstrainedValues) {
    static_assert(std::is_aggregate_v<ReadableRecord>);
    static_assert(!std::is_default_constructible_v<ReadableRecord>);
    auto const result{read_record_source(
        R"(#(:record #(:child "root" 2) (#(:child "first" 0) #(:child "second" 2))
                   (1 2 3) #f :none 1 1 "untitled" readable_name))")};
    ASSERT_TRUE(result);
    ReadableRecord const expected{.child = {.name = *ioj::NonEmptyString::try_make("root")},
                                  .values = {{*ioj::NonEmptyString::try_make("first"), 0},
                                             {*ioj::NonEmptyString::try_make("second")}},
                                  .points = {1.f, 2.f, 3.f},
                                  .enabled = false,
                                  .maybe = std::nullopt,
                                  .mode = EPlainFixture::ReadableName};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, *result);
}

TEST(GeneratedS7Reader, AcceptsInclusiveConstraintBounds) {
    for (auto const scale : {0.5f, 5.f}) {
        SCOPED_TRACE(scale);
        auto const result{read_record_source(std::format(
            R"(#(:record #(:child "root" 2) () (0 0 0) #t 7 {} 1 "untitled" First))", scale))};
        ASSERT_TRUE(result);
        ReadableRecord const expected{.child = {.name = *ioj::NonEmptyString::try_make("root")},
                                      .scale = scale};
        EXPECT_PRED_FORMAT2(structurally_equal, expected, *result);
    }
}

TEST(GeneratedS7Reader, ChecksTagAndArityBeforeDecodingFields) {
    for (auto source : {"'(:child :name \"name\" :count 2)",
                        "#()",
                        "#(child 1 2)",
                        "#(:wrong 1 2)",
                        "#(:child 1)",
                        "#(:child 1 2 3)"}) {
        SCOPED_TRACE(source);
        auto const result{read_source<ReadableChild>(source)};
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error().front().node_path, "record");
    }
}

TEST(GeneratedS7Reader, ReportsIndependentInvalidSlotsBySchemaName) {
    auto const result{read_record_source(
        R"(#(:record #(:child 42 2) (#(:child "" 2)) (1 2) 7 :none 0 0 "" unknown))")};
    ASSERT_FALSE(result);
    for (auto path : {"record.child.name",
                      "record.values[0].name",
                      "record.points",
                      "record.enabled",
                      "record.scale",
                      "record.offset",
                      "record.title",
                      "record.mode"}) {
        EXPECT_TRUE(std::ranges::any_of(result.error(), [&](auto const& error) {
            return error.node_path == path && !error.message.empty();
        })) << path;
    }
    for (auto scale : {"+inf.0", "6", "0.25"}) {
        auto const invalid{read_record_source(std::format(
            R"(#(:record #(:child "root" 2) () (0 0 0) #t 7 {} 1 "untitled" First))", scale))};
        ASSERT_FALSE(invalid);
        EXPECT_EQ(invalid.error().front().node_path, "record.scale");
    }
}

TEST(GeneratedS7Reader, DecodesFixedPositionalRecordsAndChecksArityAndConstraints) {
    EXPECT_TRUE(read_source<EmptyPositional>("#(:empty-position)"));
    EXPECT_FALSE(read_source<EmptyPositional>("#(:empty-position 1)"));
    auto result{read_source<PositionalChild>(R"(#(:position "name" 3))")};
    ASSERT_TRUE(result);
    EXPECT_PRED_FORMAT2(
        structurally_equal, (PositionalChild{*ioj::NonEmptyString::try_make("name"), 3}), *result);
    for (auto source : {R"(#(:position "name"))",
                        R"(#(:position "name" 3 4))",
                        R"(#(:wrong "name" 3))",
                        R"(#(:position "" -1))"}) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(read_source<PositionalChild>(source));
    }
    auto invalid{read_source<PositionalChild>(R"(#(:position "name" -1))")};
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().front().node_path, "record.count");
}

TEST(GeneratedS7Reader, RequiresFieldsEvenWhenTheRecordHasValidDefaults) {
    EXPECT_FALSE(read_source<DefaultReadable>("#(:default)"));
    EXPECT_FALSE(read_source<DefaultReadable>("#(:default 2)"));
    auto complete{read_source<DefaultReadable>("#(:default 2 3)")};
    ASSERT_TRUE(complete);
    EXPECT_PRED_FORMAT2(structurally_equal, (DefaultReadable{2, 3}), *complete);
}

}
