#include "test_support.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/score_record.h>
#include <ioj/profiles/timestamp.h>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace ioj {
TEST(ProfilePersistence, RecoversValidBackupWhenPrimaryIsCorruptOrMissing) {
    ProfileDirectory directory;
    auto root{directory.root / std::filesystem::path{u8"profiles-λ-保存"}};
    auto manager{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(
        manager->append_score_record({.date = 1, .level_name = NonEmptyString::make("first")}));
    ASSERT_TRUE(
        manager->append_score_record({.date = 2, .level_name = NonEmptyString::make("last")}));
    auto primary{root / "Default Profile.bsave"};
    std::fstream file{primary, std::ios::in | std::ios::out | std::ios::binary};
    std::string bytes{std::istreambuf_iterator<char>{file}, {}};
    ASSERT_NE(bytes.find("last"), std::string::npos);
    file.seekp(static_cast<std::streamoff>(bytes.find("last")));
    file.put('X');
    file.close();
    auto recovered{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_EQ(recovered->active_records().front().level_name.ref(), "first");
    std::filesystem::remove(primary);
    recovered = ProfileManager::open(root, IOJ_LEVEL_SCRIPTS);
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_TRUE(
        recovered->append_score_record({.level_name = NonEmptyString::make("after recovery")}));
}
TEST(ProfilePersistence, RecoversValidBackupAfterChecksumValidModuleFailure) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ScoreRecord const original{.level_name = NonEmptyString::make("first")};
    ASSERT_TRUE(manager->append_score_record(original));
    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("second")}));
    std::ofstream{directory.root / "Default Profile.bsave", std::ios::binary}
        << "; crc32 6734ea29\n"
           "(import \"Libraries/constructors.scm\" (profile make-profile) profile-metadata)\n"
           "(define profile (make-profile :version 1 :metadata (profile-metadata :profile-id "
           "\"Default Profile\") :score-records (list)))\n"
           "(export profile)";
    auto const recovered{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_EQ(recovered->active_records().front(), original);
}
TEST(ProfilePersistence, FailedReplacementPreservesPublishedRecordsAndRollsBackManager) {
    ProfileDirectory directory;
    auto const root{directory.path / "profiles"};
    auto manager{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ScoreRecord const original{.date = 1, .level_name = NonEmptyString::make("level"), .kills = 3};
    ASSERT_TRUE(manager->append_score_record(original));
    auto const backup{root / "Default Profile.bsave.bak"};
    std::filesystem::remove(backup);
    std::filesystem::create_directory(backup);
    EXPECT_FALSE(manager->append_score_record(
        {.date = 2, .level_name = NonEmptyString::make("level"), .kills = 8}));
    ASSERT_EQ(manager->active_records().size(), 1u);
    EXPECT_EQ(manager->active_records()[0], original);
    auto reloaded{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded);
    ASSERT_EQ(reloaded->active_records().size(), 1u);
    EXPECT_EQ(reloaded->active_records().front(), original);
    for (auto const& entry : std::filesystem::directory_iterator{root}) {
        EXPECT_EQ(entry.path().filename().string().find(".tmp."), std::string::npos);
    }
}
TEST(ProfilePersistence, ListsCorruptInactiveProfileAndReportsFailureWhenLoaded) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    EXPECT_FALSE(manager->activate_profile("../escape"));
    auto created{manager->create_profile("Other")};
    ASSERT_EQ(created.result, CreateProfileResult::succeeded);
    auto damaged{directory.root / "Default Profile.bsave"};
    std::ofstream{damaged} << "corrupt";
    auto reloaded{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded);
    EXPECT_EQ(reloaded->profile_ids().size(), 2u);
    EXPECT_FALSE(reloaded->load_profile("Default Profile"));
    EXPECT_FALSE(reloaded->activate_profile("Default Profile"));
    EXPECT_EQ(reloaded->active_profile_id(), created.profile_id);
    ASSERT_TRUE(
        reloaded->append_score_record({.level_name = NonEmptyString::make("active level")}));
}
TEST(ProfilePersistence, RejectsChecksumValidIncompatibleVersion) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    auto const path{directory.root / "selection.bsave"};
    std::ofstream{path, std::ios::binary}
        << "; crc32 b6f58229\n"
           "(import \"Libraries/constructors.scm\" (selection make-selection))\n"
           "(define selection (make-selection :version 2 :active-profile-id \"Default Profile\"))\n"
           "(export selection)";
    auto const incompatible{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_FALSE(incompatible);
    EXPECT_NE(incompatible.error().find("selection.bsave"), std::string::npos);
    EXPECT_NE(incompatible.error().find("Unsupported save version 2"), std::string::npos);
}
TEST(ProfilePersistence, RoundTripsNestedRecordsAndTimestampBoundaries) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager) << manager.error();
    std::array const records{
        ScoreRecord{.date = std::numeric_limits<Timestamp>::min(),
                    .level_name =
                        NonEmptyString::make("Quote \" slash \\ newline\n\t\x01 UTF-8 \xc3\xa9")},
        ScoreRecord{.date = std::numeric_limits<Timestamp>::max(),
                    .level_name = NonEmptyString::make("synthetic"),
                    .team = Team::White,
                    .outcome = LevelOutcome::Defeat,
                    .kills = 7,
                    .time_seconds = NonNegativeFinite<float>{0.125f}},
    };
    ASSERT_TRUE(manager->reset_test_profile(records));

    auto const reloaded{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded) << reloaded.error();
    EXPECT_EQ(reloaded->active_metadata(), manager->active_metadata());
    EXPECT_EQ(reloaded->active_metadata().created_at, std::numeric_limits<Timestamp>::min());
    ASSERT_EQ(reloaded->active_records().size(), records.size());
    EXPECT_EQ(reloaded->active_records()[0], records[0]);
    EXPECT_EQ(reloaded->active_records()[1], records[1]);
}
TEST(ProfilePersistence, FailedSelectionRemovesNewProfileAndPreservesActiveProfile) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    auto const active{manager->active_profile_id()};
    std::filesystem::create_directory(directory.root / "selection.bsave.bak");
    auto const created{manager->create_profile("Failed creation")};
    EXPECT_EQ(created.result, CreateProfileResult::persistence_failed);
    EXPECT_EQ(manager->active_profile_id(), active);
    EXPECT_EQ(manager->profile_ids().size(), 1u);
    std::size_t profile_count{};
    for (auto const& entry : std::filesystem::directory_iterator{directory.root}) {
        if (entry.path().extension() == ".bsave" && entry.path().filename() != "selection.bsave") {
            ++profile_count;
        }
        EXPECT_EQ(entry.path().filename().string().find(".tmp."), std::string::npos);
    }
    EXPECT_EQ(profile_count, 1u);
}
TEST(ProfilePersistence, AppendingScoresLeavesSelectionAndOtherProfileFilesUntouched) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("first")}));
    ASSERT_EQ(manager->create_profile("Second").result, CreateProfileResult::succeeded);

    std::array const paths{directory.root / "selection.bsave",
                           directory.root / "selection.bsave.bak",
                           directory.root / "Default Profile.bsave",
                           directory.root / "Default Profile.bsave.bak"};
    auto const yesterday{std::filesystem::file_time_type::clock::now() - std::chrono::hours{24}};
    for (auto const& path : paths) {
        std::filesystem::last_write_time(path, yesterday);
    }
    auto const saved_time{std::filesystem::last_write_time(paths.front())};

    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("second")}));
    for (auto const& path : paths) {
        EXPECT_EQ(std::filesystem::last_write_time(path), saved_time) << path;
    }
}
TEST(ProfilePersistence, EvaluatesComputedSelectionAndIgnoresPrivateModuleBindings) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    std::ofstream{directory.root / "selection.bsave", std::ios::binary}
        << "; crc32 15dfb3ff\n"
           "(import \"Libraries/constructors.scm\" (selection make-selection))\n"
           "(define private-procedure (lambda () #f))\n"
           "(define selection (make-selection :version (+ 0 1) :active-profile-id (string-append "
           "\"Default\" \" Profile\")))\n"
           "(export selection)";
    auto const reloaded{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded);
    EXPECT_EQ(reloaded->active_profile_id(), "Default Profile");
}

TEST(ProfilePersistence, RejectsInvalidEnumsBeforePublishing) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    std::array const invalid{
        ScoreRecord{.level_name = NonEmptyString::make("level"), .team = static_cast<Team>(255)}};
    EXPECT_FALSE(manager->reset_test_profile(invalid));
    EXPECT_EQ(manager->active_profile_id(), "Default Profile");
    EXPECT_FALSE(std::filesystem::exists(directory.root / "Test Profile.bsave"));
}
}
