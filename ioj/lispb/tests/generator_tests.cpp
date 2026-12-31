#include "temporary_project.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/output.h>
#include <lispb/output_files.h>
#include <lispb/publication_options.h>

#include <gtest/gtest.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <string>
#include <string_view>

namespace lispb::cpp {
namespace {

auto single_output(std::string_view path, std::string_view contents) -> OutputFiles {
    OutputFiles output;
    output.paths.push_back(output.files.register_path(path));
    output.contents.push_back(output.storage.append(contents));
    return output;
}

auto publish_files(Diagnostics& diagnostics,
                   OutputFiles const& files,
                   std::string_view project_root,
                   std::string_view output_root) -> DiagnosticId {
    return publish(diagnostics, files, {.path_base = project_root, .output_root = output_root});
}

auto check_files(Diagnostics& diagnostics, OutputFiles const& files, std::string_view directory)
    -> ErrorOr<OutputComparison> {
    return compare_files(diagnostics, files, {.path_base = directory, .output_root = directory});
}

class OutputTest : public testing::Test {
  protected:
    ioj::Strings strings_;
    Diagnostics output_diagnostics_{strings_};
    test_support::TemporaryProject project_{
        "generator", ::testing::UnitTest::GetInstance()->current_test_info()->name()};
};
TEST_F(OutputTest, ReportsMissingGeneratedFilesAsStale) {
    auto const directory{project_.root()};
    auto const files{single_output("Generated/Missing.h", "content\n")};

    auto const comparison{check_files(output_diagnostics_, files, directory).value()};
    ASSERT_EQ(comparison.outdated.size(), 1u);
    auto const& row{comparison.outdated[0]};
    EXPECT_EQ(comparison.files.path(row.relative), "Generated/Missing.h");
    ASSERT_EQ(publish_files(output_diagnostics_, files, directory, directory), DiagnosticId{});
    ASSERT_TRUE(comparison.files.attributes(row.destination));
    ASSERT_TRUE(comparison.files.remove_file(row.destination));
    EXPECT_FALSE(check_files(output_diagnostics_, files, directory).value().outdated.empty());
}

enum class InvalidOutput { RelativeEscape, AbsoluteEscape, Duplicate };
class InvalidDirectOutputPaths : public testing::TestWithParam<InvalidOutput> {};

TEST_P(InvalidDirectOutputPaths, RejectsPaths) {
    ioj::Strings strings;
    Diagnostics diagnostics{strings};
    ioj::FrameArray<char> temporary;
    ioj::FrameArray<char> root;
    ioj::FrameArray<char> escape;
    auto const base{ioj::temporary_directory(temporary).value()};
    auto const directory{ioj::paths::join(base, "lispb-direct-output-validation-test", root)};
    OutputFiles files;
    switch (GetParam()) {
        case InvalidOutput::RelativeEscape:
            files = single_output("../escape.h", "content\n");
            break;
        case InvalidOutput::AbsoluteEscape:
            files = single_output(ioj::paths::join(base, "escape.h", escape), "content\n");
            break;
        case InvalidOutput::Duplicate:
            files = single_output("Generated/Value.h", "first");
            files.paths.push_back(files.files.register_path("generated/value.h"));
            files.contents.push_back(files.storage.append("second"));
            break;
    }

    EXPECT_FALSE(check_files(diagnostics, files, directory));
}

INSTANTIATE_TEST_SUITE_P(OutsideOutputRoot,
                         InvalidDirectOutputPaths,
                         testing::Values(InvalidOutput::RelativeEscape,
                                         InvalidOutput::AbsoluteEscape));

INSTANTIATE_TEST_SUITE_P(DuplicatePaths,
                         InvalidDirectOutputPaths,
                         testing::Values(InvalidOutput::Duplicate));

TEST_F(OutputTest, MapsAbsoluteProjectPathsIntoASeparateOutputRoot) {
    ioj::FrameArray<char> project_buffer;
    ioj::FrameArray<char> output_buffer;
    ioj::FrameArray<char> name_buffer;
    auto const project_root{ioj::paths::join(project_.root(), "project", project_buffer)};
    auto const output_root{ioj::paths::join(project_.root(), "output", output_buffer)};

    auto const files{single_output(ioj::paths::join(project_root, "Generated/Value.h", name_buffer),
                                   "content\n")};
    ASSERT_EQ(publish_files(output_diagnostics_, files, project_root, output_root), DiagnosticId{});
    EXPECT_EQ(project_.read("output/Generated/Value.h"), "content\n");
}

TEST_F(OutputTest, FormatsHeadersBeforeWritingAndChecking) {
    project_.write(".clang-format", "BasedOnStyle: LLVM\nIndentWidth: 4\nLineEnding: CRLF\n");
    project_.write("value.lispb", R"(
        (record value (member active bool))
        (export-cpp (header "Generated/Value.h" value)))");

    Compiler compiler;
    constexpr std::string_view sources[]{"value.lispb"};
    auto const directory{project_.root()};
    auto const files{compiler.compile(sources, directory)};
    ASSERT_TRUE(files);
    ASSERT_EQ(publish_files(output_diagnostics_, *files, directory, directory), DiagnosticId{});

    constexpr std::string_view destination{"Generated/Value.h"};
    auto const formatted{project_.read(destination)};
    EXPECT_TRUE(formatted.contains("\n    bool active{};"));
    EXPECT_EQ(formatted.find('\r'), std::string::npos);
    ioj::FrameArray<char> buffer;
    ioj::FileManager output;
    auto const id{output.register_path(ioj::paths::join(directory, destination, buffer))};
    auto const last_write = [&](FILETIME& timestamp) {
        auto const file{output.open_read(id)};
        return file && GetFileTime(file->get(), nullptr, nullptr, &timestamp);
    };
    FILETIME before{};
    FILETIME after{};
    ASSERT_TRUE(last_write(before));
    EXPECT_TRUE(check_files(output_diagnostics_, *files, directory).value().outdated.empty());
    ASSERT_TRUE(last_write(after));
    EXPECT_EQ(CompareFileTime(&before, &after), 0);

    std::string const original{"struct Value{bool active;};\n"};
    project_.write(destination, original);
    EXPECT_FALSE(check_files(output_diagnostics_, *files, directory).value().outdated.empty());
    EXPECT_EQ(project_.read(destination), original);

    project_.write(".clang-format", "InvalidFormatterOption: true\n");
    auto const failure{compiler.compile(sources, directory)};
    ASSERT_FALSE(failure);
    EXPECT_EQ(compiler.diagnostics().kind(failure.error()),
              DiagnosticKind::ClangFormatFailedForGeneratedOutput);
    EXPECT_EQ(project_.read(destination), original);
}

} // namespace
} // namespace lispb::cpp
