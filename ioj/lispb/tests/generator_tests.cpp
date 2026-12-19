#include "schema_sources.h"
#include "temporary_project.h"
#include "test_context.h"
#include "test_utilities.h"

#include <lispb/compilation.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

auto generated_compilation(std::vector<GeneratedFile> files) -> Compilation {
    Compilation compilation;
    for (auto& file : files) {
        compilation.add_text(std::move(file.path), std::move(file.content));
    }

    return compilation;
}

auto publish_files(Diagnostics& diagnostics,
                   std::vector<GeneratedFile> files,
                   std::filesystem::path const& project_root,
                   std::filesystem::path const& output_root) -> DiagnosticId {
    return publish(diagnostics,
                   generated_compilation(std::move(files)),
                   {.path_base = project_root, .output_root = output_root});
}

auto check_files(Diagnostics& diagnostics,
                 std::vector<GeneratedFile> files,
                 std::filesystem::path const& directory) -> ErrorOr<std::vector<OutdatedArtifact>> {
    return compare_artifacts(diagnostics,
                             generated_compilation(std::move(files)),
                             {.path_base = directory, .output_root = directory});
}

class DuplicateOutputPaths : public testing::TestWithParam<char const*> {};

TEST_P(DuplicateOutputPaths, RejectsDuringLowering) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx,
                                   std::format(R"(
(record First) (record Duplicate)
(export-cpp (header "include/Project/Generated.h" First)
            (header {} Duplicate)))",
                                               GetParam()))};

    EXPECT_FALSE(lower_graph(ctx, analyzed));
}

INSTANTIATE_TEST_SUITE_P(Generator,
                         DuplicateOutputPaths,
                         testing::Values("include/Project/Generated.h",
                                         "include/Project/generated.h"));

class OutputTest : public testing::Test {
  protected:
    Strings strings_;
    Diagnostics output_diagnostics_{strings_};
    test_support::TemporaryProject project_{
        "generator", ::testing::UnitTest::GetInstance()->current_test_info()->name()};
    std::filesystem::path const directory_{project_.path({})};
};
TEST_F(OutputTest, ReportsMissingGeneratedFilesAsStale) {
    std::vector<GeneratedFile> const files{{"Generated/Missing.h", "content\n"}};

    EXPECT_FALSE(check_files(output_diagnostics_, files, directory_).value().empty());
    ASSERT_FALSE(publish_files(output_diagnostics_, files, directory_, directory_).value);
    ASSERT_TRUE(std::filesystem::remove(directory_ / "Generated/Missing.h"));
    EXPECT_FALSE(check_files(output_diagnostics_, files, directory_).value().empty());
}

class InvalidDirectOutputPaths : public testing::TestWithParam<std::vector<GeneratedFile>> {};

TEST_P(InvalidDirectOutputPaths, RejectsPaths) {
    TestContext ctx;
    auto const directory{std::filesystem::temp_directory_path() /
                         "lispb-direct-output-validation-test"};
    EXPECT_FALSE(check_files(ctx.diagnostics, GetParam(), directory));
}

INSTANTIATE_TEST_SUITE_P(OutsideOutputRoot,
                         InvalidDirectOutputPaths,
                         testing::Values(std::vector<GeneratedFile>{{"../escape.h", "content\n"}},
                                         std::vector<GeneratedFile>{
                                             {std::filesystem::temp_directory_path() / "escape.h",
                                              "content\n"}}));

INSTANTIATE_TEST_SUITE_P(DuplicatePaths,
                         InvalidDirectOutputPaths,
                         testing::Values(std::vector<GeneratedFile>{
                             {"Generated/Value.h", "first"}, {"generated/value.h", "second"}}));

TEST_F(OutputTest, PreservesDestinationWhenAtomicReplacementFails) {
    std::filesystem::create_directories(directory_ / "Generated/Value.h");

    EXPECT_NE(publish_files(output_diagnostics_,
                            {GeneratedFile{"Generated/Value.h", "replacement\n"}},
                            directory_,
                            directory_)
                  .value,
              0u);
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

    EXPECT_NE(publish_files(output_diagnostics_,
                            {GeneratedFile{"linked/Escape.h", "content\n"}},
                            output_root,
                            output_root)
                  .value,
              0u);
    EXPECT_FALSE(std::filesystem::exists(outside / "Escape.h"));
}

TEST_F(OutputTest, MapsAbsoluteProjectPathsIntoASeparateOutputRoot) {
    auto const& base{directory_};
    auto const project_root{base / "project"};
    auto const output_root{base / "output"};

    ASSERT_FALSE(publish_files(output_diagnostics_,
                               {GeneratedFile{project_root / "Generated/Value.h", "content\n"}},
                               project_root,
                               output_root)
                     .value);
    EXPECT_TRUE(std::filesystem::exists(output_root / "Generated/Value.h"));
}

TEST(Generator, AppliesHeaderPreludeSettings) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
(record Value)

(export-cpp (header "Value.h" :prelude ("class Forward;") Value))
)")};

    auto const files{render_ok(ctx, analyzed)};
    ASSERT_EQ(files.size(), 1);
    EXPECT_TRUE(files[0].content.contains("class Forward;"));
}

TEST_F(OutputTest, FormatsHeadersBeforeWritingAndChecking) {
    {
        std::ofstream style{directory_ / ".clang-format"};
        style << "BasedOnStyle: LLVM\nIndentWidth: 4\nLineEnding: CRLF\n";
    }
    std::vector<GeneratedFile> const original{
        {"Generated/Value.h", "struct Value{int number;};\n"}};
    auto files{original};
    FileFormatter formatter{output_diagnostics_, directory_};
    ASSERT_FALSE(formatter.format_files(files).value);
    ASSERT_FALSE(publish_files(output_diagnostics_, files, directory_, directory_).value);
    auto const destination{directory_ / "Generated/Value.h"};
    auto read = [&] {
        std::ifstream input{destination, std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    };
    EXPECT_TRUE(read().contains("    int number;"));
    EXPECT_EQ(read().find('\r'), std::string::npos);
    auto const timestamp{std::filesystem::last_write_time(destination)};
    EXPECT_TRUE(check_files(output_diagnostics_, files, directory_).value().empty());
    EXPECT_EQ(std::filesystem::last_write_time(destination), timestamp);
    {
        std::ofstream output{destination, std::ios::binary};
        output << original.front().content;
    }
    EXPECT_FALSE(check_files(output_diagnostics_, files, directory_).value().empty());
    EXPECT_EQ(read(), original.front().content);
    {
        std::ofstream style{directory_ / ".clang-format"};
        style << "InvalidFormatterOption: true\n";
    }
    EXPECT_NE(formatter.format_files(files).value, 0u);
    EXPECT_EQ(read(), original.front().content);
}

} // namespace
} // namespace lispb::cpp
