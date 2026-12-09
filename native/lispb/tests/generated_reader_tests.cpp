#include <ioj/expected.h>
#include <ioj/s7/interpreter.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>
#include <Mixed_reader.h>
#include <NestedSettings_reader.h>
#include <ReaderDependency_reader.h>
#include <Records_reader.h>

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
    auto const valid{read_source<ScalarSettings>("'(:scalar :health 42)")};
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->health.value(), 42);
    EXPECT_FALSE(read_source<ScalarSettings>("'(:scalar :health -1)"));
    EXPECT_FALSE(read_source<ScalarSettings>("'(:scalar :health 256)"));
    EXPECT_FALSE(read_source<ScalarSettings>("'(:scalar :health 101)"));
    EXPECT_FALSE(read_source<ScalarSettings>("'(:scalar :health 9)"));
    EXPECT_FALSE(read_source<ScalarSettings>("'(:scalar :health 91)"));
}

TEST(GeneratedS7Reader, ReadsCompleteConstrainedRecords) {
    auto result{read_source<RangeSettings>(
        "'(:ranges :range (:range :minimum 20 :maximum 30) :enabled #f)")};
    ASSERT_TRUE(result);
    EXPECT_PRED_FORMAT2(structurally_equal, (RangeValue{20, 30}), result->range.ref());
    EXPECT_FALSE(result->enabled);
    auto invalid{read_source<RangeSettings>(
        "'(:ranges :range (:range :minimum 30 :maximum 20) :enabled #f)")};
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
    EXPECT_TRUE(read_source<EmptyReadable>("'(:empty)"));
    EXPECT_FALSE(read_source<EmptyReadable>("'(:empty :extra 1)"));
    auto const recursive{read_source<RecursiveReadable>(
        "'(:recursive :children ((:recursive :children ((:recursive :children ())))))")};
    ASSERT_TRUE(recursive);
    RecursiveReadable const expected{{RecursiveReadable{{RecursiveReadable{}}}}};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, *recursive);
    auto const dependency{
        read_source<ReaderDependency>(R"('(:dependent :child (:child :name "nested" :count 2)))")};
    ASSERT_TRUE(dependency);
    EXPECT_PRED_FORMAT2(structurally_equal,
                        (ReadableChild{.name = *ioj::NonEmptyString::try_make("nested")}),
                        dependency->child);
}

TEST(GeneratedS7Reader, PreservesExactIntegerBounds) {
    auto const minimum{read_source<BoundedInteger>("'(:integer :value -9223372036854775808)")};
    ASSERT_TRUE(minimum);
    EXPECT_EQ(minimum->value, std::numeric_limits<std::int64_t>::min());
    auto const maximum{read_source<BoundedInteger>("'(:integer :value 9223372036854775806)")};
    ASSERT_TRUE(maximum);
    EXPECT_EQ(maximum->value, std::numeric_limits<std::int64_t>::max() - 1);
    EXPECT_FALSE(read_source<BoundedInteger>("'(:integer :value 9223372036854775807)"));
}

TEST(GeneratedS7Reader, ComposesRecordsContainersEnumsAndConstrainedValues) {
    auto const result{read_record_source(R"('(:record :child (:child :name "root" :count 2)
        :values ((:child :name "first" :count 0) (:child :name "second" :count 2))
        :scale 1 :offset 1 :title "untitled" :samples (1 2 3) :enabled #f :maybe :none :mode readable_name))")};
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

TEST(GeneratedS7Reader, PreservesDefaultsAndInclusiveConstraints) {
    for (auto const scale : {0.5f, 5.f}) {
        SCOPED_TRACE(scale);
        auto const result{read_record_source(std::format(
            R"('(:record :child (:child :name "root" :count 2) :values () :samples (0 0 0) :enabled #t :maybe 7 :mode First :offset 1 :title "untitled" :scale {}))",
            scale))};
        ASSERT_TRUE(result);
        ReadableRecord const expected{.child = {.name = *ioj::NonEmptyString::try_make("root")},
                                      .scale = scale};
        EXPECT_PRED_FORMAT2(structurally_equal, expected, *result);
    }
}

TEST(GeneratedS7Reader, ReportsStructuralAndValueErrorsWithFieldPaths) {
    struct Case {
        std::string_view fields;
        AstErrorCode code;
        std::string_view path;
    };
    for (auto const& test :
         {Case{":child (:child)", AstErrorCode::MissingProperty, "record.child.name"},
          Case{":maybe", AstErrorCode::MissingValue, "record[3]"},
          Case{":unknown 1", AstErrorCode::UnknownProperty, "record.unknown"},
          Case{":enabled #t :enabled #f", AstErrorCode::DuplicateProperty, "record[5]"},
          Case{":scale 0", AstErrorCode::InvalidNumber, "record.scale"},
          Case{":scale +inf.0", AstErrorCode::InvalidNumber, "record.scale"},
          Case{":scale 6", AstErrorCode::InvalidNumber, "record.scale"},
          Case{":scale 0.25", AstErrorCode::InvalidNumber, "record.scale"},
          Case{":offset 0", AstErrorCode::InvalidNumber, "record.offset"},
          Case{":title \"\"", AstErrorCode::InvalidType, "record.title"},
          Case{":samples (1 2)", AstErrorCode::InvalidType, "record.samples"},
          Case{":values ((:child :name \"\"))", AstErrorCode::InvalidType, "record.values[0].name"},
          Case{":mode unknown", AstErrorCode::UnknownSymbol, "record.mode"}}) {
        SCOPED_TRACE(test.fields);
        auto const source{
            test.fields.starts_with(":child")
                ? std::format("'(:record {})", test.fields)
                : std::format(R"('(:record :child (:child :name "root" :count 2) {}))",
                              test.fields)};
        auto const result{read_record_source(source)};
        ASSERT_FALSE(result);
        EXPECT_TRUE(std::ranges::any_of(result.error(), [&](AstDiagnostic const& error) {
            return error.code == test.code && error.node_path == test.path &&
                   !error.message.empty();
        }));
    }
    auto const absent{read_record_source("'(:record)")};
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().front().node_path, "record.child");
    EXPECT_FALSE(read_record_source("'(:wrong)"));
}

TEST(GeneratedS7Reader, KeepsValueErrorsWhenTheRecordAlsoHasStructuralErrors) {
    auto const result{read_record_source(
        R"('(:record :child (:child :name 42) :enabled 7 :extra #t :enabled #f :scale 0))")};
    ASSERT_FALSE(result);
    EXPECT_TRUE(std::ranges::any_of(result.error(), [](auto const& error) {
        return error.code == AstErrorCode::MissingProperty;
    }));
    for (auto const path :
         {"record.child.name", "record.enabled", "record.extra", "record[7]", "record.scale"}) {
        EXPECT_TRUE(std::ranges::any_of(result.error(), [&](auto const& error) {
            return error.node_path == path;
        })) << path;
    }
}

TEST(GeneratedS7Reader, DecodesFixedPositionalRecordsAndChecksArityAndConstraints) {
    EXPECT_TRUE(read_source<EmptyPositional>("'(:empty-position)"));
    EXPECT_FALSE(read_source<EmptyPositional>("'(:empty-position 1)"));
    auto result{read_source<PositionalChild>(R"('(:position "name" 3))")};
    ASSERT_TRUE(result);
    EXPECT_PRED_FORMAT2(
        structurally_equal, (PositionalChild{*ioj::NonEmptyString::try_make("name"), 3}), *result);
    for (auto source : {R"('(:position "name"))",
                        R"('(:position "name" 3 4))",
                        R"('(:wrong "name" 3))",
                        R"('(:position "" -1))"}) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(read_source<PositionalChild>(source));
    }
    auto invalid{read_source<PositionalChild>(R"('(:position "name" -1))")};
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().front().node_path, "record.count");
}

TEST(GeneratedS7Reader, RequiresFieldsEvenWhenTheRecordHasValidDefaults) {
    EXPECT_FALSE(read_source<DefaultReadable>("'(:default)"));
    EXPECT_FALSE(read_source<DefaultReadable>("'(:default :count 2)"));
    auto complete{read_source<DefaultReadable>("'(:default :count 2 :maybe 3)")};
    ASSERT_TRUE(complete);
    EXPECT_PRED_FORMAT2(structurally_equal, (DefaultReadable{2, 3}), *complete);
}

TEST(GeneratedS7Reader, UsesCompactMasksAndSupportsMoreThan64Fields) {
    enum class Small : std::uint8_t { Required, Optional };
    static_assert(std::same_as<RecordMask<Small, 2>, ioj::FieldMask<Small, 2>>);
    std::array<std::string_view, 2> constexpr names{"required", "optional"};
    auto constexpr required{required_fields<Small, 2>({Small::Required})};
    RecordMask<Small, 2> seen;
    AstDiagnostics errors;
    require_fields<Small>(seen, required, names, "record", errors);
    ASSERT_EQ(errors.size(), 1u);
    seen.set(Small::Required);
    errors.clear();
    require_fields<Small>(seen, required, names, "record", errors);
    EXPECT_TRUE(errors.empty());

    enum class Large : std::uint8_t { Last = 64 };
    auto constexpr large_names{[] {
        std::array<std::string_view, 65> result{};
        result.back() = "last";
        return result;
    }()};
    auto constexpr large_required{required_fields<Large, 65>({Large::Last})};
    RecordMask<Large, 65> large_seen;
    require_fields<Large>(large_seen, large_required, large_names, "record", errors);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors.front().node_path, "record.last");
    large_seen.set(Large::Last);
    errors.clear();
    require_fields<Large>(large_seen, large_required, large_names, "record", errors);
    EXPECT_TRUE(errors.empty());
}
}
