#include "test_support.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/progression.h>

#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>

namespace ioj::profiles {

namespace save_profile_manager_test {
auto make_record(Timestamp date, std::string level, KillCount kills) -> ScoreRecord {
    return {.date = date,
            .level_name = NonEmptyString::make(std::move(level)),
            .outcome = LevelOutcome::Victory,
            .kills = kills,
            .time_seconds = NonNegativeFinite<float>{60.f}};
}
}

TEST(ProfileManager, CreatesEmptyDefaultProfile) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager);
    ASSERT_EQ(manager->profile_ids().size(), 1u);
    EXPECT_EQ(manager->profile_ids().front(), manager->active_profile_id());
    EXPECT_EQ(manager->active_metadata().display_name.ref(), "Default Profile");
    EXPECT_TRUE(manager->active_records().empty());
}
TEST(ProfileManager, CreatesAndActivatesUniquelyNamedProfiles) {

    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager) << "Profile manager initialises";

    auto const empty{manager->create_profile("   ")};
    EXPECT_EQ(empty.result, CreateProfileResult::empty_name) << "Whitespace-only name is rejected";

    auto const created{manager->create_profile("  Commander  ")};
    EXPECT_EQ(created.result, CreateProfileResult::succeeded) << "Profile is created";
    EXPECT_EQ(manager->active_profile_id(), created.profile_id) << "New profile is activated";
    EXPECT_EQ(profile_display_name(created.profile_id), "Commander");
    EXPECT_EQ(manager->active_metadata().display_name.ref(), "Commander");

    auto const duplicate{manager->create_profile("commander")};
    EXPECT_EQ(duplicate.result, CreateProfileResult::duplicate_name)
        << "Names are unique without regard to case";

    auto const invalid{manager->create_profile("Invalid/Name")};
    EXPECT_EQ(invalid.result, CreateProfileResult::invalid_name);
}

TEST(ProfileManager, RoutesResultsAndResetsOnlyTheTestProfile) {

    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager) << "Profile manager initialises";
    auto const default_profile_id{manager->active_profile_id()};
    auto const default_record{
        save_profile_manager_test::make_record(test_date(2026, 8, 20), "DefaultBattle", 3)};
    EXPECT_TRUE(manager->append_score_record(default_record)) << "Default result is appended";

    std::vector<ScoreRecord> const fixture{
        save_profile_manager_test::make_record(test_date(2026, 8, 21), "TestBattleOne", 5),
        save_profile_manager_test::make_record(test_date(2026, 8, 22), "TestBattleTwo", 7),
    };
    EXPECT_TRUE(manager->reset_test_profile(fixture)) << "Test profile is reset";
    auto const test_profile_id{manager->active_profile_id()};
    EXPECT_TRUE(test_profile_id != default_profile_id) << "Test profile differs from default";

    auto default_profile{manager->load_profile(default_profile_id)};
    auto test_profile{manager->load_profile(test_profile_id)};
    ASSERT_TRUE(default_profile);
    ASSERT_TRUE(test_profile);
    EXPECT_EQ(default_profile->score_records.size(), 1u);
    EXPECT_EQ(test_profile->score_records.size(), 2u);

    EXPECT_TRUE(manager->reset_test_profile(fixture)) << "Repeated reset succeeds";
    EXPECT_TRUE(manager->active_profile_id() == test_profile_id)
        << "Reset test profile remains active";
    EXPECT_EQ(manager->active_records().size(), 2) << "Reset does not duplicate fixture outcomes";

    EXPECT_FALSE(manager->activate_profile("missing"));
    EXPECT_EQ(manager->active_profile_id(), test_profile_id);
    EXPECT_TRUE(manager->activate_profile(default_profile_id))
        << "Available profile can be activated";
    EXPECT_EQ(manager->active_profile_id(), default_profile_id)
        << "Activation switches the active profile";
}

TEST(ProfileManager, LevelCompletionPersistsAcrossManagerReload) {

    ProfileDirectory directory;
    std::string profile_id;
    {
        auto manager{ProfileManager::open(directory.root)};
        ASSERT_TRUE(manager) << "Profile manager initialises";
        auto created{manager->create_profile("Pilot")};
        ASSERT_EQ(created.result, CreateProfileResult::succeeded);
        profile_id = created.profile_id;
        auto const record{
            save_profile_manager_test::make_record(test_date(2026, 9, 5), "asteroid-field", 4)};
        EXPECT_TRUE(manager->append_score_record(record)) << "Completion is saved";
    }

    auto reloaded{ProfileManager::open(directory.root)};
    ASSERT_TRUE(reloaded) << "Profile manager reloads";
    EXPECT_EQ(reloaded->active_profile_id(), profile_id) << "Active profile is restored";
    auto const progress{summarize_level_progress(levels::LevelId{std::string{"asteroid-field"}},
                                                 reloaded->active_records())};
    EXPECT_TRUE(progress.state() == LevelProgressState::Completed)
        << "Reloaded level remains completed";
}

TEST(ProfileManager, AppendsRecordsAndReportsBestTimes) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager);

    auto const first_record{
        save_profile_manager_test::make_record(test_date(2026, 9, 10), "first-level", 2)};
    auto const second_record{
        save_profile_manager_test::make_record(test_date(2026, 9, 11), "second-level", 3)};
    auto const first_save{manager->append_score_record(first_record)};
    ASSERT_TRUE(first_save);
    EXPECT_TRUE(*first_save);
    auto const second_save{manager->append_score_record(second_record)};
    ASSERT_TRUE(second_save);
    EXPECT_TRUE(*second_save);

    auto faster{first_record};
    faster.time_seconds = NonNegativeFinite<float>{50.f};
    auto const faster_save{manager->append_score_record(faster)};
    ASSERT_TRUE(faster_save);
    EXPECT_TRUE(*faster_save);
    auto slower{first_record};
    slower.time_seconds = NonNegativeFinite<float>{55.f};
    auto const slower_save{manager->append_score_record(slower)};
    ASSERT_TRUE(slower_save);
    EXPECT_FALSE(*slower_save);

    auto reloaded{ProfileManager::open(directory.root)};
    ASSERT_TRUE(reloaded);
    auto const records{reloaded->active_records()};
    ASSERT_EQ(records.size(), 4u);
    EXPECT_EQ(records[0], first_record);
    EXPECT_EQ(records[1], second_record);
    EXPECT_EQ(records[2], faster);
    EXPECT_EQ(records[3], slower);
}

TEST(ProfileManager, PersistsLargeFinitePerRecordDurations) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager);
    ScoreRecord const first{.date = 1,
                            .level_name = NonEmptyString::make("first"),
                            .time_seconds =
                                NonNegativeFinite<float>{std::numeric_limits<float>::max()}};
    ScoreRecord const second{.date = 2,
                             .level_name = NonEmptyString::make("second"),
                             .time_seconds =
                                 NonNegativeFinite<float>{std::numeric_limits<float>::max()}};

    ASSERT_TRUE(manager->append_score_record(first));
    ASSERT_TRUE(manager->append_score_record(second));
    ASSERT_EQ(manager->active_records().size(), 2u);
    EXPECT_EQ(manager->active_records()[0], first);
    EXPECT_EQ(manager->active_records()[1], second);

    std::ifstream file{directory.root / "Default Profile.bsave", std::ios::binary};
    ASSERT_TRUE(file);
    std::string const source{std::istreambuf_iterator<char>{file}, {}};
    std::string_view const derived_keys[]{
        ":last-played-at", ":total-simulation-duration-seconds", ":total-kills", ":outcome-count"};
    for (auto const key : derived_keys) {
        EXPECT_EQ(source.find(key), std::string::npos);
    }

    auto const reloaded{ProfileManager::open(directory.root)};
    ASSERT_TRUE(reloaded);
    ASSERT_EQ(reloaded->active_records().size(), 2u);
    EXPECT_EQ(reloaded->active_records()[0], first);
    EXPECT_EQ(reloaded->active_records()[1], second);
}

TEST(ProfileManager, DisplayNamesRecognizeOnlyGeneratedIdentitySuffixes) {
    EXPECT_EQ(profile_display_name("Default Profile"), "Default Profile");
    EXPECT_EQ(profile_display_name("Co-op--Replay"), "Co-op--Replay");
    EXPECT_EQ(profile_display_name("Pilot--0123456789abcdef0123456789abcdef"), "Pilot");
    EXPECT_EQ(profile_display_name("Pilot--0123456789abcdef0123456789abcdeg"),
              "Pilot--0123456789abcdef0123456789abcdeg");
}

TEST(ProfileManager, ListsFileNamesWithoutOpeningInactiveProfiles) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root)};
    ASSERT_TRUE(manager);
    std::string const first{"Pilot--00000000000000000000000000000001"};
    std::string const second{"Pilot--00000000000000000000000000000002"};
    for (auto const& id : {second, std::string{"Co-op--Replay"}, first}) {
        std::ofstream file{directory.root / (id + ".bsave"), std::ios::binary};
        ASSERT_TRUE(file);
        file << "corrupt inactive profile";
    }
    ASSERT_TRUE(manager->refresh());
    auto const ids{manager->profile_ids()};
    ASSERT_EQ(ids.size(), 4u);
    EXPECT_EQ(ids[0], "Co-op--Replay");
    EXPECT_EQ(ids[1], "Default Profile");
    EXPECT_EQ(ids[2], first);
    EXPECT_EQ(ids[3], second);
    EXPECT_FALSE(manager->load_profile(first));

    auto reopened{ProfileManager::open(directory.root)};
    ASSERT_TRUE(reopened) << reopened.error();
    EXPECT_EQ(reopened->profile_ids().size(), 4u);
}

}
