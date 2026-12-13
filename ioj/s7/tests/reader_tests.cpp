#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/expected.h>
#include <ioj/s7/field_constraints.h>
#include <ioj/s7/field_reader.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/source_format.h>
#include <ioj/s7/writer.h>
#include <ioj/testing/structural_diff.h>
#include <ioj/vector.h>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ioj::s7::tests {
using ioj::testing::structurally_equal;

struct MoveOnlyField {
    MoveOnlyField() = default;
    MoveOnlyField(MoveOnlyField const&) = delete;
    MoveOnlyField(MoveOnlyField&&) = default;

    int value{};
};

TEST(SchemeReader, TakesStagedFieldsByCopyOrMove) {
    std::optional<int> number{7};
    EXPECT_EQ(take_field(number), 7);

    std::optional<std::optional<int>> nested{std::in_place, 8};
    EXPECT_EQ(take_field(nested), std::optional{8});

    std::optional<std::string> text{"field"};
    EXPECT_EQ(take_field(text), "field");

    static_assert(std::is_trivially_copyable_v<MoveOnlyField>);
    static_assert(!std::is_copy_constructible_v<MoveOnlyField>);
    std::optional<MoveOnlyField> move_only{std::in_place};
    move_only->value = 9;
    EXPECT_EQ(take_field(move_only).value, 9);
}

template <typename T>
auto read_source(std::string_view const source, ReadMode mode = ReadMode::Create) -> ReadResult<T> {
    Interpreter interpreter;
    auto ast{interpreter.evaluate_ast(source)};
    if (!ast) {
        return ioj::err<ReadResult<T>>(std::move(ast.error()));
    }
    return read<T>(Reader{*ast, mode}, ast->root, "test");
}

template <typename T>
auto read_numeric(std::string_view const source) -> ReadResult<void> {
    return read_source<T>(source).transform([](T) {});
}

struct NumericReaderCase {
    char const* name;
    ReadResult<void> (*read)(std::string_view);
    std::vector<std::string_view> rejected;
    AstErrorCode error_code{AstErrorCode::InvalidNumber};
};

using SchemeNumericReader = ::testing::TestWithParam<NumericReaderCase>;

TEST_P(SchemeNumericReader, RejectsInvalidSources) {
    auto const& test{GetParam()};
    for (auto const source : test.rejected) {
        SCOPED_TRACE(source);
        auto const result{test.read(source)};
        ASSERT_FALSE(result);
        ASSERT_EQ(result.error().size(), 1u);
        EXPECT_EQ(result.error().front().code, test.error_code);
        EXPECT_EQ(result.error().front().node_path, "test");
    }
}

INSTANTIATE_TEST_SUITE_P(
    NumericConversions,
    SchemeNumericReader,
    ::testing::Values(
        NumericReaderCase{"Int32",
                          read_numeric<std::int32_t>,
                          {"2147483648",
                           "2147483648.0",
                           "-2147483649",
                           "1.5",
                           "3/2",
                           literals::nan,
                           literals::positive_infinity,
                           literals::true_value,
                           "\"123\""}},
        NumericReaderCase{"Int64",
                          read_numeric<std::int64_t>,
                          {"9223372036854775808.0", "-9223372036854777856.0"}},
        NumericReaderCase{"UInt64", read_numeric<std::uint64_t>, {"18446744073709551616.0", "-1"}},
        NumericReaderCase{"Float", read_numeric<float>, {"1e100"}},
        NumericReaderCase{
            "Double", read_numeric<double>, {literals::true_value}, AstErrorCode::InvalidType}),
    [](auto const& info) { return info.param.name; });

TEST(SchemeReader, PreservesNumericValues) {
    EXPECT_EQ(read_source<std::int64_t>("9223372036854775807"),
              std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(read_source<std::int64_t>("9007199254740993"), INT64_C(9007199254740993));
    EXPECT_EQ(read_source<std::int64_t>("-9223372036854775808"),
              std::numeric_limits<std::int64_t>::min());
    EXPECT_EQ(read_source<std::int32_t>("4294967294/2"), std::numeric_limits<std::int32_t>::max());
    EXPECT_EQ(read_source<std::uint64_t>("18446744073709549568.0"), UINT64_C(18446744073709549568));
    EXPECT_EQ(read_source<float>("1/4"), 0.25f);
    EXPECT_EQ(read_source<double>(literals::positive_infinity),
              std::numeric_limits<double>::infinity());
    EXPECT_EQ(read_source<double>(literals::negative_infinity),
              -std::numeric_limits<double>::infinity());
    auto const nan{read_source<double>(literals::nan)};
    ASSERT_TRUE(nan);
    EXPECT_TRUE(std::isnan(*nan));
}

struct RealFormattingCase {
    char const* name;
    double value;
};

using SchemeRealFormatting = ::testing::TestWithParam<RealFormattingCase>;

TEST_P(SchemeRealFormatting, PreservesValueAndType) {
    Interpreter interpreter;
    auto const value{GetParam().value};
    auto const source{format_real(value)};
    SCOPED_TRACE(source);
    auto const ast{interpreter.evaluate_ast(source)};
    ASSERT_TRUE(ast);
    ASSERT_EQ(ast->node(ast->root).kind, NodeKind::Real);
    auto const actual{ast->real(ast->root)};
    if (std::isnan(value)) {
        EXPECT_TRUE(std::isnan(actual));
    } else {
        EXPECT_EQ(actual, value);
        EXPECT_EQ(std::signbit(actual), std::signbit(value));
    }
}

INSTANTIATE_TEST_SUITE_P(
    RealValues,
    SchemeRealFormatting,
    ::testing::Values(
        RealFormattingCase{"Zero", 0.0},
        RealFormattingCase{"NegativeZero", -0.0},
        RealFormattingCase{"Whole", 1.0},
        RealFormattingCase{"Fractional", -1.25},
        RealFormattingCase{"Maximum", std::numeric_limits<double>::max()},
        RealFormattingCase{"PositiveInfinity", std::numeric_limits<double>::infinity()},
        RealFormattingCase{"NegativeInfinity", -std::numeric_limits<double>::infinity()},
        RealFormattingCase{"NaN", std::numeric_limits<double>::quiet_NaN()}),
    [](auto const& info) { return info.param.name; });

TEST(SchemeSourceFormatting, FormatsSubnormalValue) {
    EXPECT_EQ(format_real(std::numeric_limits<double>::denorm_min()), "5e-324");
}

TEST(SchemeReader, ReadsConstrainedValuesWithoutInvalidDefaults) {
    auto const positive{read_source<PositiveFinite<float>>("0.25")};
    ASSERT_TRUE(positive);
    EXPECT_EQ(positive->get(), 0.25f);
    EXPECT_FALSE(read_source<PositiveFinite<float>>("0"));
    EXPECT_FALSE(read_source<PositiveFinite<float>>(literals::positive_infinity));
    EXPECT_EQ(read_source<NonNegative<int>>("0")->get(), 0);
    EXPECT_FALSE(read_source<NonNegative<int>>("-1"));
    EXPECT_EQ(read_source<NonEmptyString>("\"name\"")->ref(), "name");
    EXPECT_FALSE(read_source<NonEmptyString>("\"\""));
    EXPECT_FALSE(read_source<std::string>("'name"));
    EXPECT_FALSE(read_source<bool>("0"));
    EXPECT_FALSE(*read_source<bool>(literals::false_value));
}

TEST(SchemeReader, RequiresNumericVectorsForGeometryAndListsForCollections) {
    for (auto source : {"#(1 2 3)", "(int-vector 1 2 3)", "(float-vector 1 2 3)"}) {
        auto const result{read_source<Vector3f>(source)};
        ASSERT_TRUE(result) << source;
        EXPECT_EQ(*result, (Vector3f{1.f, 2.f, 3.f}));
    }
    for (auto source : {"'(1 2 3)", "#(1 2)", "#(1 bad 3)", "(make-vector '(1 3) 2)"}) {
        EXPECT_FALSE(read_source<Vector3f>(source)) << source;
    }
    EXPECT_FALSE(read_source<std::vector<int>>("#(1 2 3)"));
}

TEST(SchemeReader, ComposesContainersAndDistinguishesAbsence) {
    using Values = std::vector<std::array<std::optional<NonNegative<int>>, 2>>;
    auto const values{read_source<Values>("'((1 :none) (0 2))")};
    ASSERT_TRUE(values);
    Values const expected{{NonNegative<int>::try_make(1), std::nullopt},
                          {NonNegative<int>::try_make(0), NonNegative<int>::try_make(2)}};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, *values);
    EXPECT_TRUE(read_source<std::vector<int>>("'()")->empty());
    EXPECT_TRUE((read_source<std::array<int, 0>>("'()")));
    EXPECT_FALSE((read_source<std::array<int, 2>>("'(1)")));
    auto const overflow{read_source<Vector3f>("#(4 5 1e100)")};
    ASSERT_FALSE(overflow);
    ASSERT_EQ(overflow.error().size(), 1u);
    EXPECT_EQ(overflow.error().front().code, AstErrorCode::InvalidNumber);
    EXPECT_EQ(overflow.error().front().node_path, "test[2]");
    auto const boolean{read_source<std::optional<bool>>(literals::false_value)};
    ASSERT_TRUE(boolean);
    EXPECT_PRED_FORMAT2(structurally_equal, std::optional{false}, *boolean);
    auto const empty{read_source<std::optional<std::vector<int>>>("'()")};
    ASSERT_TRUE(empty);
    EXPECT_PRED_FORMAT2(structurally_equal, std::optional{std::vector<int>{}}, *empty);
    auto const invalid{read_source<Values>("'((1 -2) (3 -4))")};
    ASSERT_FALSE(invalid);
    ASSERT_EQ(invalid.error().size(), 2u);
    EXPECT_EQ(invalid.error()[0].node_path, "test[0][1]");
    EXPECT_EQ(invalid.error()[1].node_path, "test[1][1]");
}

TEST(SchemeReader, AppliesConstraintsToValuesAndPresentOptionals) {
    EXPECT_FALSE(constraints::nonzero(0));
    EXPECT_TRUE(constraints::nonzero(-1));
    EXPECT_FALSE(constraints::positive(0.f));
    EXPECT_TRUE(constraints::nonnegative(0.f));
    EXPECT_FALSE(constraints::finite(std::numeric_limits<double>::infinity()));
    EXPECT_TRUE(constraints::finite(3));
    EXPECT_FALSE(constraints::nonempty(std::string{}));
    EXPECT_TRUE(constraints::nonempty(*NonEmptyString::try_make("value")));
    EXPECT_TRUE(constraints::minimum(5)(std::optional<int>{}));
    EXPECT_FALSE(constraints::minimum(5)(std::optional{4}));
    EXPECT_TRUE(constraints::minimum(5)(5));
    EXPECT_TRUE(constraints::maximum(5)(5));
    EXPECT_FALSE(constraints::maximum(5)(6));
    EXPECT_FALSE(constraints::maximum(INT64_MAX)(std::numeric_limits<std::uint64_t>::max()));
    EXPECT_FALSE(constraints::minimum(0u)(-1));
    EXPECT_FALSE(constraints::minimum(std::ldexp(1.0, 63))(INT64_MAX));
    EXPECT_FALSE(constraints::maximum(UINT64_MAX)(std::ldexp(1.0, 64)));
    EXPECT_TRUE(constraints::maximum(std::ldexp(1.0, 63))(INT64_MAX));
    EXPECT_TRUE(constraints::minimum(UINT64_MAX)(std::ldexp(1.0, 64)));
    EXPECT_FALSE(constraints::minimum(127.1)(std::int8_t{127}));
    EXPECT_FALSE(constraints::maximum(-128.1)(std::int8_t{-128}));
    EXPECT_TRUE(constraints::maximum(4.5)(4));
    EXPECT_FALSE(constraints::minimum(4.5)(4));
    EXPECT_FALSE(constraints::maximum(std::numeric_limits<double>::quiet_NaN())(0));
}

TEST(SchemeReader, SnapshotIntegersRequireExactSchemeValues) {
    EXPECT_EQ(read_source<std::int64_t>(serialize(std::numeric_limits<std::int64_t>::min()),
                                        ReadMode::Snapshot),
              std::numeric_limits<std::int64_t>::min());
    EXPECT_EQ(read_source<std::int64_t>("9007199254740993", ReadMode::Snapshot),
              INT64_C(9007199254740993));
    EXPECT_EQ(read_source<int>("2/1", ReadMode::Snapshot), 2);
    EXPECT_FALSE(read_source<int>("3/2", ReadMode::Snapshot));
    EXPECT_FALSE(read_source<int>("1.0", ReadMode::Snapshot));
    EXPECT_FALSE(read_source<std::int64_t>("9007199254740993.0", ReadMode::Snapshot));
    EXPECT_EQ(read_source<int>("1.0"), 1);
}

TEST(SchemeReader, RoundTripsEveryByteInStringsAndNestedLists) {
    std::string bytes;
    for (unsigned int value{}; value < 256; ++value) {
        bytes.push_back(static_cast<char>(value));
    }
    std::vector<std::vector<std::string>> const values{{bytes, "", "quoted \" and \\"}, {}};
    auto const encoded{serialize(values)};
    auto const actual{read_source<std::vector<std::vector<std::string>>>(encoded)};
    ASSERT_TRUE(actual);
    EXPECT_EQ(*actual, values);
}
}
