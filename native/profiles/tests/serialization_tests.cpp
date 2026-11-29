#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_selection_reader.h>
#include <ioj/profiles/profile_selection_writer.h>
#include <ioj/profiles/profile_snapshot_reader.h>
#include <ioj/profiles/profile_snapshot_writer.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/record_constructors.h>
#include <ioj/s7/writer.h>

#include <gtest/gtest.h>

#include <expected>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace ioj::profiles {
namespace serialization_tests {
template <typename T>
auto read_module(std::string_view source, char const* export_name) -> s7::ReadResult<T> {
    s7::Interpreter interpreter;
    auto initialized{
        interpreter.evaluate(std::format("(begin\n{}\n)", s7::s7_record_constructors()))};
    if (!initialized) {
        return s7::read_error(
            s7::AstErrorCode::EvaluationFailed, "$", std::move(initialized.error()));
    }
    auto ast{interpreter.import_source_ast(source, "profile-fixture.bsave", export_name)};
    if (!ast) {
        return std::unexpected{std::move(ast.error())};
    }
    return s7::read<T>(s7::Reader{*ast, s7::ReadMode::Snapshot}, ast->root, "$");
}

template <typename T>
auto read_record(std::string_view expression) -> s7::ReadResult<T> {
    return read_module<T>(std::format("(define saved-value {})\n(export saved-value)", expression),
                          "saved-value");
}
}
TEST(ProfileSerialization, RoundTripsNestedRecordsAndTimestampBoundaries) {
    ProfileSnapshot const original{
        .metadata = {.profile_id = NonEmptyString::make("fixture"),
                     .display_name =
                         NonEmptyString::make("Quote \" slash \\ newline\n\t\x01 UTF-8 \xc3\xa9"),
                     .created_at = std::numeric_limits<Timestamp>::min()},
        .score_records = {{.date = std::numeric_limits<Timestamp>::max(),
                           .level_name = NonEmptyString::make("synthetic"),
                           .team = Team::White,
                           .outcome = LevelOutcome::Defeat,
                           .end_reason = sim::RunEndReason::DurationReached,
                           .kills = 7,
                           .time_seconds = NonNegativeFinite<float>{0.125f}}}};
    auto const text{s7::serialize(original)};
    EXPECT_TRUE(text.starts_with("(profile"));
    auto const decoded{serialization_tests::read_record<ProfileSnapshot>(text)};
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, original);
}

TEST(ProfileSerialization, RejectsIncompleteDuplicateUnknownAndOutOfRangeFields) {
    std::string_view const invalid[]{"(selection :version 1)",
                                     "(selection :version 1 :active-profile-id \"x\" :version 1)",
                                     "(selection :version 1 :active-profile-id \"x\" :extra 0)",
                                     "(selection :version -1 :active-profile-id \"x\")",
                                     "(selection :version 4294967296 :active-profile-id \"x\")",
                                     "(selection :version 1.5 :active-profile-id \"x\")",
                                     "(selection :version 1 :active-profile-id \"\")"};
    for (auto const expression : invalid) {
        SCOPED_TRACE(expression);
        EXPECT_FALSE(serialization_tests::read_record<ProfileSelection>(expression));
    }
}

TEST(ProfileSerialization, ComputesExportedValuesAndIgnoresPrivateBindings) {
    auto const decoded{serialization_tests::read_module<ProfileSelection>(R"(
        (define private-procedure (lambda () #f))
        (define saved-value
          (selection :version (+ 0 1) :active-profile-id (string-append "de" "fault")))
        (export (rename saved-value selection)))",
                                                                          "selection")};
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->version, 1u);
    EXPECT_EQ(decoded->active_profile_id.ref(), "default");
}

TEST(ProfileSerialization, RequiresTheDeclaredExportAndValidModuleSource) {
    std::string_view const invalid[]{
        "(define saved-value (selection :version 1 :active-profile-id \"x\"))",
        "(define saved-value (selection :version 1 :active-profile-id \"x\")) (export saved-value)",
        "(export missing)",
        "(define saved-value (selection :version 1 :active-profile-id \"x\") (export saved-value)",
        "(error 'fixture \"broken module\")"};
    for (auto const source : invalid) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(serialization_tests::read_module<ProfileSelection>(source, "selection"));
    }
}

TEST(ProfileSerialization, RejectsMissingFieldsWithinNestedRecords) {
    EXPECT_FALSE(serialization_tests::read_record<ProfileSnapshot>(
        "(profile :version 1 :metadata (profile-metadata :profile-id \"x\") :score-records "
        "(list))"));
    ProfileMetadata const metadata{.profile_id = NonEmptyString::make("fixture"),
                                   .display_name = NonEmptyString::make("Fixture")};
    EXPECT_FALSE(serialization_tests::read_record<ProfileSnapshot>(std::format(
        "(profile :version 1 :metadata {} :score-records (list (score :level-name \"level\")))",
        s7::serialize(metadata))));
}

TEST(ProfileSerialization, EnforcesGeneratedConstraintsWhenReadingMetadata) {
    auto const read_metadata{
        [](std::string_view id, std::string_view name, std::string_view created_at = "0") {
            return serialization_tests::read_record<ProfileMetadata>(std::format(
                R"((profile-metadata :profile-id "{}" :display-name "{}" :created-at {}))",
                id,
                name,
                created_at));
        }};
    ASSERT_TRUE(read_metadata("fixture", "Fixture"));
    EXPECT_FALSE(read_metadata("", "Fixture"));
    EXPECT_FALSE(read_metadata("fixture", ""));
    EXPECT_FALSE(read_metadata("fixture", "Fixture", "1.5"));
}

TEST(ProfileSerialization, EnforcesGeneratedConstraintsWhenReadingScoreRecords) {
    auto const score{[](std::string_view fields) {
        return std::format("(score :date 1 :level-name \"level\" :team 'white :outcome 'defeat "
                           ":end-reason 'duration_reached {})",
                           fields);
    }};
    ASSERT_TRUE(serialization_tests::read_record<ScoreRecord>(score(":kills 0 :time-seconds 0")));
    EXPECT_FALSE(serialization_tests::read_record<ScoreRecord>(score(":kills 0 :time-seconds -1")));
    EXPECT_FALSE(
        serialization_tests::read_record<ScoreRecord>(score(":kills 0 :time-seconds 1e39")));
    EXPECT_FALSE(serialization_tests::read_record<ScoreRecord>(score(":kills -1 :time-seconds 0")));
    EXPECT_FALSE(serialization_tests::read_record<ScoreRecord>(score(":kills 0")));
    EXPECT_FALSE(serialization_tests::read_record<ScoreRecord>(
        "(score :date 1 :level-name \"level\" :team 'unknown :outcome 'defeat :end-reason "
        "'duration_reached :kills 0 :time-seconds 0)"));
    EXPECT_FALSE(serialization_tests::read_record<ScoreRecord>(
        "(score :date 1 :level-name \"\" :team 'white :outcome 'defeat :end-reason "
        "'duration_reached "
        ":kills 0 :time-seconds 0)"));
}

}
