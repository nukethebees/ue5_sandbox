#include "test_support.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/score_record.h>
#include <ioj/profiles/timestamp.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace ioj {
TEST(ProfilePersistence, RecoversValidBackupWhenPrimaryIsCorruptOrMissing) {
    ProfileDirectory directory;
    FrameArray<char> root_buffer;
    auto const root{paths::join(directory.root(), "profiles-λ-保存", root_buffer)};
    auto manager{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(
        manager->append_score_record({.date = 1, .level_name = NonEmptyString::make("first")}));
    ASSERT_TRUE(
        manager->append_score_record({.date = 2, .level_name = NonEmptyString::make("last")}));
    FrameArray<char> name;
    auto& files{directory.files()};
    auto const primary{files.register_path(paths::join(root, "Default Profile.bsave", name))};
    FrameArray<char> buffer;
    auto const bytes{files.read(primary, buffer)};
    ASSERT_TRUE(bytes);
    auto const offset{bytes->find("last")};
    ASSERT_NE(offset, std::string_view::npos);
    buffer.data()[offset] = 'X';
    ASSERT_TRUE(files.write(primary, *bytes));
    auto recovered{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_EQ(recovered->active_records().front().level_name.ref(), "first");
    ASSERT_TRUE(files.remove_file(primary));
    recovered = ProfileManager::open(root, IOJ_LEVEL_SCRIPTS);
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_TRUE(
        recovered->append_score_record({.level_name = NonEmptyString::make("after recovery")}));
}
TEST(ProfilePersistence, RecoversValidBackupAfterChecksumValidModuleFailure) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ScoreRecord const original{.level_name = NonEmptyString::make("first")};
    ASSERT_TRUE(manager->append_score_record(original));
    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("second")}));
    ASSERT_TRUE(directory.files().write(
        directory.file("Default Profile.bsave"),
        "; crc32 779d5fd7\n"
        "(import \"Libraries/constructors.scm\" (profile make-profile))\n"
        "(define profile (make-profile :version 2 :profile-id \"Default Profile\" "
        ":score-records (list)))\n"
        "(export profile)"));
    auto const recovered{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(recovered);
    ASSERT_EQ(recovered->active_records().size(), 1u);
    EXPECT_EQ(recovered->active_records().front(), original);
}
TEST(ProfilePersistence, FailedBackupPreservesSavedRecordsAndRollsBackManager) {
    ProfileDirectory directory;
    auto const root{directory.root()};
    auto manager{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ScoreRecord const original{.date = 1, .level_name = NonEmptyString::make("level"), .kills = 3};
    ASSERT_TRUE(manager->append_score_record(original));
    auto const backup{directory.file("Default Profile.bsave.bak")};
    ASSERT_TRUE(directory.files().remove_file(backup));
    ASSERT_TRUE(directory.files().create_directory(backup));
    EXPECT_FALSE(manager->append_score_record(
        {.date = 2, .level_name = NonEmptyString::make("level"), .kills = 8}));
    ASSERT_EQ(manager->active_records().size(), 1u);
    EXPECT_EQ(manager->active_records()[0], original);
    auto reloaded{ProfileManager::open(root, IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded);
    ASSERT_EQ(reloaded->active_records().size(), 1u);
    EXPECT_EQ(reloaded->active_records().front(), original);
}
TEST(ProfilePersistence, ListsCorruptInactiveProfileAndReportsFailureWhenLoaded) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    EXPECT_FALSE(manager->activate_profile("../escape"));
    auto created{manager->create_profile("Other")};
    ASSERT_EQ(created.result, CreateProfileResult::succeeded);
    ASSERT_TRUE(directory.files().write(directory.file("Default Profile.bsave"), "corrupt"));
    auto reloaded{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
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
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(directory.files().write(
        directory.file("selection.bsave"),
        "; crc32 b6f58229\n"
        "(import \"Libraries/constructors.scm\" (selection make-selection))\n"
        "(define selection (make-selection :version 2 :active-profile-id \"Default Profile\"))\n"
        "(export selection)"));
    auto const incompatible{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_FALSE(incompatible);
    EXPECT_NE(incompatible.error().find("selection.bsave"), std::string::npos);
    EXPECT_NE(incompatible.error().find("Unsupported save version 2"), std::string::npos);
}
TEST(ProfilePersistence, RoundTripsNestedRecordsAndTimestampBoundaries) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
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

    auto const reloaded{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded) << reloaded.error();
    EXPECT_EQ(reloaded->active_profile(), manager->active_profile());
    EXPECT_EQ(reloaded->active_profile().created_at, std::numeric_limits<Timestamp>::min());
    ASSERT_EQ(reloaded->active_records().size(), records.size());
    EXPECT_EQ(reloaded->active_records()[0], records[0]);
    EXPECT_EQ(reloaded->active_records()[1], records[1]);
}
TEST(ProfilePersistence, FailedSelectionRemovesNewProfileAndPreservesActiveProfile) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    auto const active{manager->active_profile_id()};
    auto& files{directory.files()};
    ASSERT_TRUE(files.create_directory(directory.file("selection.bsave.bak")));
    auto const created{manager->create_profile("Failed creation")};
    EXPECT_EQ(created.result, CreateProfileResult::persistence_failed);
    EXPECT_EQ(manager->active_profile_id(), active);
    EXPECT_EQ(manager->profile_ids().size(), 1u);
    std::size_t profile_count{};
    DirectoryEntries entries;
    ASSERT_TRUE(files.enumerate(files.register_path(directory.root()), entries));
    auto const count{entries.ids.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const name{paths::filename(files.path(entries.ids[i]))};
        if (!entries.attributes[i].directory() && name.ends_with(".bsave") &&
            name != "selection.bsave") {
            ++profile_count;
        }
    }
    EXPECT_EQ(profile_count, 1u);
}
TEST(ProfilePersistence, AppendingScoresLeavesSelectionAndOtherProfileFilesUntouched) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("first")}));
    ASSERT_EQ(manager->create_profile("Second").result, CreateProfileResult::succeeded);

    constexpr std::array names{"selection.bsave",
                               "selection.bsave.bak",
                               "Default Profile.bsave",
                               "Default Profile.bsave.bak"};
    SYSTEMTIME date{};
    date.wYear = 2000;
    date.wMonth = 1;
    date.wDay = 1;
    FILETIME saved_time{};
    ASSERT_TRUE(SystemTimeToFileTime(&date, &saved_time));
    FrameArray<char> buffer;
    for (auto const name : names) {
        auto const path{paths::join(directory.root(), name, buffer)};
        auto const handle{CreateFileA(path.data(),
                                      FILE_WRITE_ATTRIBUTES,
                                      FILE_SHARE_READ,
                                      nullptr,
                                      OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL,
                                      nullptr)};
        ASSERT_NE(handle, INVALID_HANDLE_VALUE) << path;
        FileHandle const file{handle};
        ASSERT_TRUE(SetFileTime(file.get(), nullptr, nullptr, &saved_time)) << path;
    }

    ASSERT_TRUE(manager->append_score_record({.level_name = NonEmptyString::make("second")}));
    for (auto const name : names) {
        auto const path{paths::join(directory.root(), name, buffer)};
        auto const file{directory.files().open_read(directory.file(name))};
        ASSERT_TRUE(file) << path;
        FILETIME observed{};
        ASSERT_TRUE(GetFileTime(file->get(), nullptr, nullptr, &observed)) << path;
        EXPECT_EQ(CompareFileTime(&observed, &saved_time), 0) << path;
    }
}
TEST(ProfilePersistence, EvaluatesComputedSelectionAndIgnoresPrivateModuleBindings) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    ASSERT_TRUE(directory.files().write(
        directory.file("selection.bsave"),
        "; crc32 15dfb3ff\n"
        "(import \"Libraries/constructors.scm\" (selection make-selection))\n"
        "(define private-procedure (lambda () #f))\n"
        "(define selection (make-selection :version (+ 0 1) :active-profile-id (string-append "
        "\"Default\" \" Profile\")))\n"
        "(export selection)"));
    auto const reloaded{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(reloaded);
    EXPECT_EQ(reloaded->active_profile_id(), "Default Profile");
}

TEST(ProfilePersistence, RejectsInvalidEnumsBeforePublishing) {
    ProfileDirectory directory;
    auto manager{ProfileManager::open(directory.root(), IOJ_LEVEL_SCRIPTS)};
    ASSERT_TRUE(manager);
    std::array const invalid{
        ScoreRecord{.level_name = NonEmptyString::make("level"), .team = static_cast<Team>(255)}};
    EXPECT_FALSE(manager->reset_test_profile(invalid));
    EXPECT_EQ(manager->active_profile_id(), "Default Profile");
    auto const attributes{directory.files().attributes(directory.file("Test Profile.bsave"))};
    ASSERT_FALSE(attributes);
    EXPECT_TRUE(is_missing(attributes.error()));
}
}
