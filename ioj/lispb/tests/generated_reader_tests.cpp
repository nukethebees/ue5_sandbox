#include <ioj/constrained_strings.h>
#include <ioj/expected.h>
#include <ioj/s7/field_constraints.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/record_reader.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>
#include <PlainEnums.h>
#include <ReadableRecords_reader.h>
#include <ReaderDependency.h>
#include <Records_reader.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb::tests {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct DefaultReadable {
    static constexpr std::array<std::string_view, 2> member_names{"count", "maybe"};
    int count{2};
    std::optional<int> maybe{7};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct RecursiveReadable {
    static constexpr std::array<std::string_view, 1> member_names{"children"};
    std::vector<RecursiveReadable> children;
};

struct ReadableChild {
    static constexpr std::array<std::string_view, 2> member_names{"name", "count"};
    ioj::NonEmptyString name;
    int count{2};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct ReadableRecord {
    static constexpr std::array<std::string_view, 7> member_names{
        "child", "values", "points", "enabled", "maybe", "scale", "mode"};
    ReadableChild child;
    std::vector<ReadableChild> values;
    std::array<float, 3> points{};
    bool enabled{true};
    std::optional<int> maybe{7};
    float scale{1.f};
    codegen_compile_fixture::EPlainFixture mode{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

namespace ioj::s7 {
template <>
struct RecordSchema<lispb::tests::DefaultReadable> {
    static constexpr std::string_view tag{"default"};
    static constexpr auto field_names{lispb::tests::DefaultReadable::member_names};
};

template <>
struct RecordSchema<lispb::tests::RecursiveReadable> {
    static constexpr std::string_view tag{"recursive"};
    static constexpr auto field_names{lispb::tests::RecursiveReadable::member_names};
};

template <>
struct RecordSchema<lispb::tests::ReadableChild> {
    static constexpr std::string_view tag{"child"};
    static constexpr auto field_names{lispb::tests::ReadableChild::member_names};
};

template <>
struct RecordSchema<lispb::tests::ReadableRecord> {
    static constexpr std::string_view tag{"record"};
    static constexpr auto field_names{lispb::tests::ReadableRecord::member_names};
};

template <>
struct TypeReader<lispb::tests::ReadableRecord> : RecordReader<lispb::tests::ReadableRecord> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 5) {
            check(constraints::finite, constraints::minimum(0.5), constraints::maximum(5));
        }
    }
};
}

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
    auto const valid{read_source<ScalarSettings>("#(:scalar-settings 42)")};
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->health.value(), 42);
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar-settings -1)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar-settings 256)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar-settings 101)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar-settings 9)"));
    EXPECT_FALSE(read_source<ScalarSettings>("#(:scalar-settings 91)"));
}

auto read_record_source(std::string_view const source) -> ReadResult<ReadableRecord> {
    return read_source<ReadableRecord>(source);
}

TEST(GeneratedS7Reader, ReadsEmptyRecursiveAndCrossModuleRecords) {
    EXPECT_EQ(*read_source<ReaderEnum>("'MixedCase"), ReaderEnum::Mixed);
    EXPECT_EQ(*read_source<ReaderEnum>("'mixedcase"), ReaderEnum::Mixed);
    EXPECT_TRUE(read_source<EmptyReadable>("#(:empty-readable)"));
    EXPECT_FALSE(read_source<EmptyReadable>("#(:empty-readable 1)"));
    auto const recursive{
        read_source<RecursiveReadable>("#(:recursive (#(:recursive (#(:recursive ())))))")};
    ASSERT_TRUE(recursive);
    RecursiveReadable const expected{{RecursiveReadable{{RecursiveReadable{}}}}};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, *recursive);

    auto const dependency{
        read_source<ReaderDependency>("#(:reader-dependency #(:bounded-integer 2))")};
    ASSERT_TRUE(dependency);
    EXPECT_EQ(dependency->child.value, 2);
}

TEST(GeneratedS7Reader, PreservesExactIntegerBounds) {
    auto const minimum{read_source<BoundedInteger>("#(:bounded-integer -9223372036854775808)")};
    ASSERT_TRUE(minimum);
    EXPECT_EQ(minimum->value, std::numeric_limits<std::int64_t>::min());
    auto const maximum{read_source<BoundedInteger>("#(:bounded-integer 9223372036854775806)")};
    ASSERT_TRUE(maximum);
    EXPECT_EQ(maximum->value, std::numeric_limits<std::int64_t>::max() - 1);
    EXPECT_FALSE(read_source<BoundedInteger>("#(:bounded-integer 9223372036854775807)"));
}

TEST(GeneratedS7Reader, ComposesRecordsContainersEnumsAndConstrainedValues) {
    static_assert(std::is_aggregate_v<ReadableRecord>);
    static_assert(!std::is_default_constructible_v<ReadableRecord>);
    auto const result{read_record_source(
        R"(#(:record #(:child "root" 2) (#(:child "first" 0) #(:child "second" 2))
                   (1 2 3) #f :none 1 readable_name))")};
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
        auto const result{read_record_source(
            std::format(R"(#(:record #(:child "root" 2) () (0 0 0) #t 7 {} First))", scale))};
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
        R"(#(:record #(:child 42 2) (#(:child "" 2)) (1 2) 7 :none 0 unknown))")};
    ASSERT_FALSE(result);
    for (auto path : {"record.child.name",
                      "record.values[0].name",
                      "record.points",
                      "record.enabled",
                      "record.scale",
                      "record.mode"}) {
        EXPECT_TRUE(std::ranges::any_of(result.error(), [&](auto const& error) {
            return error.node_path == path && !error.message.empty();
        })) << path;
    }
    for (auto scale : {"+inf.0", "6", "0.25"}) {
        auto const invalid{read_record_source(
            std::format(R"(#(:record #(:child "root" 2) () (0 0 0) #t 7 {} First))", scale))};
        ASSERT_FALSE(invalid);
        EXPECT_EQ(invalid.error().front().node_path, "record.scale");
    }
}

TEST(GeneratedS7Reader, DecodesFixedPositionalRecordsAndChecksArityAndConstraints) {
    EXPECT_TRUE(read_source<EmptyPositional>("#(:empty-positional)"));
    EXPECT_FALSE(read_source<EmptyPositional>("#(:empty-positional 1)"));
    auto result{read_source<PositionalChild>("#(:positional-child 1 3)")};
    ASSERT_TRUE(result);
    EXPECT_PRED_FORMAT2(structurally_equal, (PositionalChild{1, 3}), *result);
    for (auto source : {"#(:positional-child 1)",
                        "#(:positional-child 1 3 4)",
                        "#(:wrong 1 3)",
                        "#(:positional-child #f 3)"}) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(read_source<PositionalChild>(source));
    }
    auto invalid{read_source<PositionalChild>("#(:positional-child 1 -1)")};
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
