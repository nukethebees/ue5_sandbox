#include "temporary_project.h"

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/output.h>
#include <lispb/output_files.h>
#include <lispb/publication_options.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace lispb::cpp {
namespace {

auto publish_files(Diagnostics& diagnostics,
                   OutputFiles const& files,
                   std::filesystem::path const& project_root,
                   std::filesystem::path const& output_root) -> DiagnosticId {
    return publish(diagnostics, files, {.path_base = project_root, .output_root = output_root});
}

auto check_files(Diagnostics& diagnostics,
                 OutputFiles const& files,
                 std::filesystem::path const& directory) -> ErrorOr<std::vector<OutdatedFile>> {
    return compare_files(diagnostics, files, {.path_base = directory, .output_root = directory});
}

class OutputTest : public testing::Test {
  protected:
    Strings strings_;
    Diagnostics output_diagnostics_{strings_};
    test_support::TemporaryProject project_{
        "generator", ::testing::UnitTest::GetInstance()->current_test_info()->name()};
    std::filesystem::path const directory_{project_.path({})};
};
TEST_F(OutputTest, ReportsMissingGeneratedFilesAsStale) {
    OutputFiles const files{{"Generated/Missing.h"}, {"content\n"}};

    EXPECT_FALSE(check_files(output_diagnostics_, files, directory_).value().empty());
    ASSERT_EQ(publish_files(output_diagnostics_, files, directory_, directory_), DiagnosticId{});
    ASSERT_TRUE(std::filesystem::remove(directory_ / "Generated/Missing.h"));
    EXPECT_FALSE(check_files(output_diagnostics_, files, directory_).value().empty());
}

class InvalidDirectOutputPaths : public testing::TestWithParam<OutputFiles> {};

TEST_P(InvalidDirectOutputPaths, RejectsPaths) {
    Strings strings;
    Diagnostics diagnostics{strings};
    auto const directory{std::filesystem::temp_directory_path() /
                         "lispb-direct-output-validation-test"};
    EXPECT_FALSE(check_files(diagnostics, GetParam(), directory));
}

INSTANTIATE_TEST_SUITE_P(OutsideOutputRoot,
                         InvalidDirectOutputPaths,
                         testing::Values(OutputFiles{{"../escape.h"}, {"content\n"}},
                                         OutputFiles{
                                             {std::filesystem::temp_directory_path() / "escape.h"},
                                             {"content\n"}}));

INSTANTIATE_TEST_SUITE_P(DuplicatePaths,
                         InvalidDirectOutputPaths,
                         testing::Values(OutputFiles{{"Generated/Value.h", "generated/value.h"},
                                                     {"first", "second"}}));

TEST_F(OutputTest, PreservesDestinationWhenAtomicReplacementFails) {
    std::filesystem::create_directories(directory_ / "Generated/Value.h");

    OutputFiles const files{{"Generated/Value.h"}, {"replacement\n"}};
    EXPECT_NE(publish_files(output_diagnostics_, files, directory_, directory_), DiagnosticId{});
    EXPECT_TRUE(std::filesystem::is_directory(directory_ / "Generated/Value.h"));
    EXPECT_FALSE(std::filesystem::exists(directory_ / "Generated/Value.h.lispb.tmp"));
}

TEST_F(OutputTest, RejectsOutputThroughDirectorySymlinks) {
    auto const& base{directory_};
    auto const output_root{base / "output"};
    auto const outside{base / "outside"};
    std::filesystem::create_directories(output_root);
    std::filesystem::create_directories(outside);
    std::error_code link_error;
    std::filesystem::create_directory_symlink(outside, output_root / "linked", link_error);
    if (link_error) {
        GTEST_SKIP() << "Directory symlinks are unavailable: " << link_error.message();
    }

    OutputFiles const files{{"linked/Escape.h"}, {"content\n"}};
    EXPECT_NE(publish_files(output_diagnostics_, files, output_root, output_root), DiagnosticId{});
    EXPECT_FALSE(std::filesystem::exists(outside / "Escape.h"));
}

TEST_F(OutputTest, MapsAbsoluteProjectPathsIntoASeparateOutputRoot) {
    auto const& base{directory_};
    auto const project_root{base / "project"};
    auto const output_root{base / "output"};

    OutputFiles const files{{project_root / "Generated/Value.h"}, {"content\n"}};
    ASSERT_EQ(publish_files(output_diagnostics_, files, project_root, output_root), DiagnosticId{});
    EXPECT_TRUE(std::filesystem::exists(output_root / "Generated/Value.h"));
}

TEST_F(OutputTest, FormatsHeadersBeforeWritingAndChecking) {
    project_.write(".clang-format", "BasedOnStyle: LLVM\nIndentWidth: 4\nLineEnding: CRLF\n");
    project_.write("value.lispb", R"(
        (record value (member active bool))
        (export-cpp (header "Generated/Value.h" value)))");

    Compiler compiler;
    std::filesystem::path const sources[]{"value.lispb"};
    auto const files{compiler.compile(sources, directory_)};
    ASSERT_TRUE(files) << compiler.diagnostics().message(files.error());
    ASSERT_EQ(publish_files(output_diagnostics_, *files, directory_, directory_), DiagnosticId{});

    auto const destination{directory_ / "Generated/Value.h"};
    auto const formatted{project_.read(destination)};
    EXPECT_TRUE(formatted.contains("\n    bool active{};"));
    EXPECT_EQ(formatted.find('\r'), std::string::npos);
    auto const timestamp{std::filesystem::last_write_time(destination)};
    EXPECT_TRUE(check_files(output_diagnostics_, *files, directory_).value().empty());
    EXPECT_EQ(std::filesystem::last_write_time(destination), timestamp);

    std::string const original{"struct Value{bool active;};\n"};
    project_.write(destination, original);
    EXPECT_FALSE(check_files(output_diagnostics_, *files, directory_).value().empty());
    EXPECT_EQ(project_.read(destination), original);

    project_.write(".clang-format", "InvalidFormatterOption: true\n");
    auto const failure{compiler.compile(sources, directory_)};
    ASSERT_FALSE(failure);
    EXPECT_EQ(compiler.diagnostics().kind(failure.error()),
              DiagnosticKind::ClangFormatFailedForGeneratedOutput);
    EXPECT_EQ(project_.read(destination), original);
}

} // namespace
} // namespace lispb::cpp
