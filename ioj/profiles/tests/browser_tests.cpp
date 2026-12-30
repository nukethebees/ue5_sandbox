#include "test_support.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/profiles/score_record.h>

#include <gtest/gtest.h>

#include <string>

namespace ioj {

TEST(SaveGameBrowser, LoadsSelectedMetadataFromTheActiveProfile) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    SaveGameBrowser browser;

    auto const created{manager->create_profile("Second")};
    ASSERT_EQ(created.result, CreateProfileResult::succeeded);
    ASSERT_TRUE(manager->append_score_record(
        {.date = 1, .level_name = NonEmptyString::make("level"), .kills = 4}));
    ASSERT_TRUE(browser.load_profile_report(*manager, created.profile_id));
    auto const* report{browser.loaded_profile_report()};
    ASSERT_NE(report, nullptr);
    EXPECT_EQ(report->total_kills, 4u);
    EXPECT_EQ(report->profile_id, manager->active_profile().profile_id);
    EXPECT_EQ(report->display_name, manager->active_profile().display_name);
    EXPECT_EQ(report->created_at, manager->active_profile().created_at);
}

TEST(SaveGameBrowser, ReportsAreLoadedLazilyAndInvalidationClearsTheCache) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    auto const first_profile{manager->active_profile_id()};
    ASSERT_TRUE(
        manager->append_score_record({.date = 1, .level_name = NonEmptyString::make("level")}));
    auto const second{manager->create_profile("Second")};
    ASSERT_EQ(second.result, CreateProfileResult::succeeded);

    SaveGameBrowser browser;
    EXPECT_EQ(browser.loaded_profile_report(), nullptr);
    ASSERT_TRUE(browser.load_profile_report(*manager, first_profile));
    EXPECT_EQ(browser.loaded_profile_report()->outcomes.size(), 1u);
    EXPECT_EQ(manager->active_profile_id(), second.profile_id);

    ASSERT_TRUE(manager->activate_profile(first_profile));
    ASSERT_TRUE(
        manager->append_score_record({.date = 2, .level_name = NonEmptyString::make("another")}));
    ASSERT_TRUE(manager->activate_profile(second.profile_id));
    ASSERT_TRUE(browser.load_profile_report(*manager, first_profile));
    EXPECT_EQ(browser.loaded_profile_report()->outcomes.size(), 1u);

    browser.invalidate();
    EXPECT_EQ(browser.loaded_profile_report(), nullptr);
    ASSERT_TRUE(browser.load_profile_report(*manager, first_profile));
    EXPECT_EQ(browser.loaded_profile_report()->outcomes.size(), 2u);
    EXPECT_FALSE(browser.load_profile_report(*manager, "missing"));
    EXPECT_EQ(browser.loaded_profile_report(), nullptr);
}

TEST(ProfileAdapter, AdaptsTypedLevelResultsIntoReportOutcomes) {

    ProfileClass profile{
        .profile_id = NonEmptyString::make("profile"),
        .display_name = NonEmptyString::make("Profile"),
    };
    profile.score_records.push_back({.date = 1,
                                     .level_name = NonEmptyString::make("test_level_42"),
                                     .outcome = LevelOutcome::Defeat,
                                     .kills = 8,
                                     .time_seconds = NonNegativeFinite<float>{91.f}});
    auto const report{make_report(profile)};

    EXPECT_EQ(report.outcomes.size(), 1) << "Report has one outcome";
    EXPECT_EQ(report.last_played_at, profile.score_records[0].date);
    EXPECT_EQ(report.total_kills, 8u);
    EXPECT_DOUBLE_EQ(report.total_simulation_duration_seconds, 91.0);
    auto const& outcome{report.outcomes[0]};
    EXPECT_EQ(outcome.display_name, std::string{"Test Level 42"})
        << "Level name is formatted for display";
    EXPECT_EQ(outcome.kills, 8) << "Kills remain typed";
    EXPECT_EQ(outcome.outcome, LevelOutcome::Defeat);
}

TEST(ProfileAdapter, DerivesTotalsAndLatestDateFromEveryRecord) {
    ProfileClass profile{
        .profile_id = NonEmptyString::make("history"),
        .display_name = NonEmptyString::make("History"),
    };
    profile.score_records.push_back({.date = -100,
                                     .level_name = NonEmptyString::make("first"),
                                     .kills = 3,
                                     .time_seconds = NonNegativeFinite<float>{1.5f}});
    profile.score_records.push_back({.date = -200,
                                     .level_name = NonEmptyString::make("older"),
                                     .kills = 4,
                                     .time_seconds = NonNegativeFinite<float>{2.5f}});
    profile.score_records.push_back({.date = -50,
                                     .level_name = NonEmptyString::make("latest"),
                                     .kills = 5,
                                     .time_seconds = NonNegativeFinite<float>{3.5f}});
    auto const report{make_report(profile)};

    EXPECT_EQ(report.last_played_at, -50);
    EXPECT_EQ(report.total_kills, 12u);
    EXPECT_DOUBLE_EQ(report.total_simulation_duration_seconds, 7.5);
    EXPECT_EQ(report.outcomes.size(), profile.score_records.size());
}

}
