#include "schema_sources.h"
#include "temporary_project.h"
#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"
#include <ioj/expected.h>

#include <lispb/compiled_target.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/output.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

auto generated_target(Diagnostics& diagnostics,
                      std::vector<GeneratedFile> files,
                      std::filesystem::path const& project_root,
                      std::filesystem::path const& output_root) -> ErrorOr<CompiledTarget> {
    using Result = ErrorOr<CompiledTarget>;

    if (auto error{format_files(diagnostics, files, project_root)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    CompiledTarget target{
        .publication =
            {
                .path_base = project_root,
                .output_root = output_root,
                .entry = "fixture",
                .entries = {"fixture"},
            },
    };

    for (auto const& file : files) {
        target.compilation.add_text(file.path, file.content);
    }

    return ioj::ok<Result>(std::move(target));
}

auto publish_files(Diagnostics& diagnostics,
                   std::vector<GeneratedFile> files,
                   std::filesystem::path const& project_root,
                   std::filesystem::path const& output_root) -> DiagnosticId {
    auto generated_target_result{
        generated_target(diagnostics, std::move(files), project_root, output_root)};
    if (!generated_target_result) {
        return generated_target_result.error();
    }
    auto const& target{*generated_target_result};
    if (auto error{publish(diagnostics, target.compilation, target.publication)}; error.value) {
        return error;
    }

    return {};
}

auto check_files(Diagnostics& diagnostics,
                 std::vector<GeneratedFile> files,
                 std::filesystem::path const& directory) -> ErrorOr<ArtifactStatus> {
    using Result = ErrorOr<ArtifactStatus>;

    auto generated_target_result{
        generated_target(diagnostics, std::move(files), directory, directory)};
    if (!generated_target_result) {
        return ioj::err<Result>(generated_target_result.error());
    }
    auto const& target{*generated_target_result};
    auto compare_artifacts_result{
        compare_artifacts(diagnostics, target.compilation, target.publication)};
    if (!compare_artifacts_result) {
        return ioj::err<Result>(compare_artifacts_result.error());
    }
    return ioj::ok<Result>((*compare_artifacts_result).status);
}

auto example_manifest(TestContext& ctx) -> Manifest {
    auto const handle{
        ctx.cpp_types.intern("FHandle", {ctx.cpp_types.dependency("FHandle", "Project/Handle.h")})};
    return parse_test_manifest(ctx,
                               R"(
        (schema example :header "include/Project/Generated.h" :source "Generated.cpp" :namespace example
          (table FData :export-specifier EXAMPLE_API
            (column handles @handle)
            (column weights float)
            (column more_handles @handle))))",
                               {{"handle", handle}})
        .value();
}

TEST(Generator, LowersDynamicSoaIntoNativeOwnerAndViews) {
    TestContext ctx;
    auto const files{render_test_manifest(ctx, example_manifest(ctx)).value()};
    ASSERT_EQ(files.size(), 2);
    auto const& header{files[0].content};
    auto const& source{files[1].content};
    expect_contains_all(header,
                        {"namespace f_data",
                         "ResolvedView<",
                         "struct EXAMPLE_API CompactConstView",
                         "ioj::soa::Owner<",
                         "#include \"Project/Handle.h\""});
    expect_contains_none(header, {"void apply_permutation(", "TArray", "validate_array_sizes"});
    EXPECT_TRUE(source.contains("#include \"Project/Generated.h\""));
}

TEST(Generator, LowersSoaFieldMaskFromAnnotatedMembers) {
    TestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
        (schema mask :header "Mask.h" :source "Mask.cpp"
          (table FRows :field-mask-name FFieldMask :field-enum-name EField
            (column masks FFieldMask)
            (column first std::int32_t :mask-field true)
            (column matrix std::int32_t :mask-field true :mask-dimensions ((row_index "2") (column_index "3")))
            (column last std::int32_t :mask-field true))))")
                      .value()};

    auto const files{render_test_manifest(ctx, manifest).value()};
    auto const& header{files.at(0).content};
    expect_contains_all(
        header,
        {"enum class EField : std::uint8_t",
         "First = 0",
         "Matrix = static_cast<std::uint8_t>(First) + 1",
         "Last = static_cast<std::uint8_t>(Matrix) + (2) * (3)",
         "struct FFieldMask : ioj::FieldMask<EField, static_cast<std::size_t>(EField::Count)>",
         "matrix_field(std::int32_t const row_index, std::int32_t const column_index)",
         "SchemaColumns<FFieldMask, std::int32_t, std::int32_t, std::int32_t>"});
    EXPECT_FALSE(header.contains("CoreMinimal.h"));
}

class DuplicateOutputPaths : public testing::TestWithParam<char const*> {};

TEST_P(DuplicateOutputPaths, RejectsDuringLowering) {
    TestContext ctx;
    auto manifest{example_manifest(ctx)};
    auto duplicate{
        parse_test_manifest(
            ctx,
            std::format("(schema duplicate :header {} (record Duplicate (projections (cpp))))",
                        GetParam()))
            .value()};
    manifest.modules.push_back(duplicate.modules.front());

    EXPECT_FALSE(lower_test_manifest(ctx, manifest));
}

INSTANTIATE_TEST_SUITE_P(Generator,
                         DuplicateOutputPaths,
                         testing::Values("include/Project/Generated.h",
                                         "include/Project/generated.h"));

TEST(Generator, RendersDeterministically) {
    TestContext ctx;
    auto const modules{lower_test_manifest(ctx, example_manifest(ctx)).value()};
    EXPECT_EQ(render_modules(ctx.diagnostics, ctx.ir, modules).value().front().content,
              render_modules(ctx.diagnostics, ctx.ir, modules).value().front().content);
}

TEST(Generator, WritesAndChecksOutputRoots) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() / "lispb-generation-test"};
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    auto const files{std::vector<GeneratedFile>{{"Generated/Value.h", "value\n"}}};

    ASSERT_FALSE(publish_files(output_diagnostics, files, directory, directory).value);
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::current);
    {
        std::ofstream changed{directory / "Generated/Value.h"};
        changed << "stale\n";
    }
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::stale);
    std::filesystem::remove_all(directory, ignored);
}

TEST(Generator, ReportsMissingGeneratedFilesAsStale) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    test_support::TemporaryProject project{"generator", "missing-output"};
    auto const directory{project.path({})};
    std::vector<GeneratedFile> const files{{"Generated/Missing.h", "content\n"}};

    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::stale);
    ASSERT_FALSE(publish_files(output_diagnostics, files, directory, directory).value);
    ASSERT_TRUE(std::filesystem::remove(directory / "Generated/Missing.h"));
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::stale);
}

class InvalidDirectOutputPaths : public testing::TestWithParam<std::vector<GeneratedFile>> {};

TEST_P(InvalidDirectOutputPaths, RejectsPaths) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() /
                         "lispb-direct-output-validation-test"};
    EXPECT_FALSE(check_files(output_diagnostics, GetParam(), directory));
}

INSTANTIATE_TEST_SUITE_P(OutsideOutputRoot,
                         InvalidDirectOutputPaths,
                         testing::Values(std::vector<GeneratedFile>{{"../escape.h", "content\n"}},
                                         std::vector<GeneratedFile>{
                                             {std::filesystem::temp_directory_path() / "escape.h",
                                              "content\n"}}));

INSTANTIATE_TEST_SUITE_P(DuplicateAndReservedPaths,
                         InvalidDirectOutputPaths,
                         testing::Values(std::vector<GeneratedFile>{{"Generated/Value.h", "first"},
                                                                    {"generated/value.h",
                                                                     "second"}},
                                         std::vector<GeneratedFile>{{".lispb-outputs", "value"}}));

TEST(Generator, TracksDetectsAndRemovesOrphanedGeneratedFiles) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() / "lispb-orphan-generation-test"};
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    auto const generated_content{"// This file is autogenerated. Do not edit by hand.\nvalue\n"};
    auto const initial{std::vector<GeneratedFile>{
        {"Generated/First.h", generated_content},
        {"Generated/Second.h", generated_content},
    }};
    auto const remaining{std::vector<GeneratedFile>{{"Generated/First.h", generated_content}}};

    ASSERT_FALSE(publish_files(output_diagnostics, initial, directory, directory).value);
    EXPECT_TRUE(std::filesystem::exists(directory / ".lispb-outputs"));
    EXPECT_EQ(check_files(output_diagnostics, remaining, directory).value(), ArtifactStatus::stale);
    EXPECT_TRUE(std::filesystem::exists(directory / "Generated/Second.h"));

    ASSERT_FALSE(publish_files(output_diagnostics, remaining, directory, directory).value);
    EXPECT_FALSE(std::filesystem::exists(directory / "Generated/Second.h"));
    EXPECT_EQ(check_files(output_diagnostics, remaining, directory).value(),
              ArtifactStatus::current);
    std::filesystem::remove_all(directory, ignored);
}

TEST(Generator, RefusesToRemoveModifiedOrphanedFiles) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() / "lispb-modified-orphan-test"};
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    auto const generated_content{"// This file is autogenerated. Do not edit by hand.\nvalue\n"};
    auto const initial{std::vector<GeneratedFile>{
        {"Generated/Keep.h", generated_content},
        {"Generated/Modified.h", generated_content},
    }};
    ASSERT_FALSE(publish_files(output_diagnostics, initial, directory, directory).value);
    {
        std::ofstream modified{directory / "Generated/Modified.h", std::ios::binary};
        modified << "hand-written\n";
    }

    EXPECT_NE(publish_files(output_diagnostics,
                            {GeneratedFile{"Generated/Keep.h", generated_content}},
                            directory,
                            directory)
                  .value,
              0u);
    EXPECT_TRUE(std::filesystem::exists(directory / "Generated/Modified.h"));
    std::filesystem::remove_all(directory, ignored);
}

TEST(Generator, PreservesDestinationWhenAtomicReplacementFails) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() / "lispb-atomic-write-test"};
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    std::filesystem::create_directories(directory / "Generated/Value.h");

    EXPECT_NE(publish_files(output_diagnostics,
                            {GeneratedFile{"Generated/Value.h", "replacement\n"}},
                            directory,
                            directory)
                  .value,
              0u);
    EXPECT_TRUE(std::filesystem::is_directory(directory / "Generated/Value.h"));
    EXPECT_FALSE(std::filesystem::exists(directory / "Generated/Value.h.lispb.tmp"));
    std::filesystem::remove_all(directory, ignored);
}

TEST(Generator, RejectsOutputThroughDirectorySymlinks) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const base{std::filesystem::temp_directory_path() / "lispb-symlink-containment-test"};
    auto const output_root{base / "output"};
    auto const outside{base / "outside"};
    std::error_code ignored;
    std::filesystem::remove_all(base, ignored);
    std::filesystem::create_directories(output_root);
    std::filesystem::create_directories(outside);
    std::error_code link_error;
    std::filesystem::create_directory_symlink(outside, output_root / "linked", link_error);
    if (link_error) {
        std::filesystem::remove_all(base, ignored);
        GTEST_SKIP() << "Directory symlinks are unavailable: " << link_error.message();
    }

    EXPECT_NE(publish_files(output_diagnostics,
                            {GeneratedFile{"linked/Escape.h", "content\n"}},
                            output_root,
                            output_root)
                  .value,
              0u);
    EXPECT_FALSE(std::filesystem::exists(outside / "Escape.h"));
    std::filesystem::remove_all(base, ignored);
}

TEST(Generator, MapsAbsoluteProjectPathsIntoASeparateOutputRoot) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const base{std::filesystem::temp_directory_path() / "lispb-absolute-project-path-test"};
    auto const project_root{base / "project"};
    auto const output_root{base / "output"};
    std::error_code ignored;
    std::filesystem::remove_all(base, ignored);

    ASSERT_FALSE(publish_files(output_diagnostics,
                               {GeneratedFile{project_root / "Generated/Value.h", "content\n"}},
                               project_root,
                               output_root)
                     .value);
    EXPECT_TRUE(std::filesystem::exists(output_root / "Generated/Value.h"));
    std::filesystem::remove_all(base, ignored);
}

TEST(Generator, LowersFacadeWithPrivateBindingAndSourceDefinitions) {
    TestContext ctx;
    auto manifest{parse_test_manifest(
                      ctx,
                      R"(
        (schema facade :header "Facade.h" :source "Facade.cpp"
          (facade FFacade @target target :validation ("check(target != nullptr);")
            :validation-dependencies (check) :bind-access private :friends (FOwner) :definitions-in-source true
            (method get int32 (parameter index int32)))))",
                      {{"target",
                        ctx.cpp_types.intern(
                            "FTarget", {ctx.cpp_types.dependency("FTarget", "Project/Target.h")})}})
                      .value()};

    manifest.types.add(
        "check",
        ctx.cpp_types.intern("check", {ctx.cpp_types.dependency("check", "CoreMinimal.h")}));

    auto const files{render_test_manifest(ctx, manifest).value()};
    ASSERT_EQ(files.size(), 2);
    expect_contains_all(files[0].content, {"friend class FOwner;", "FTarget* target{nullptr};"});
    expect_contains_all(files[1].content,
                        {"void FFacade::bind(FTarget& new_target)", "return target->get(index);"});

    auto& store{ctx.declarations};
    auto module{manifest.modules.front()};
    auto facade{store.items(store.normal_modules.declarations[module]).front()};
    store.facades.friend_kind[facade] = lispb::LanguageKeyword::struct_;
    store.normal_modules.declarations[module] = store.range({facade});
    manifest.modules.front() = module;
    auto const struct_files{render_test_manifest(ctx, manifest).value()};
    EXPECT_TRUE(struct_files[0].content.contains("friend struct FOwner;"));
}

TEST(Generator, LowersFacadeWithReferenceTarget) {
    TestContext ctx;
    auto manifest{parse_test_manifest(
                      ctx,
                      R"(
        (schema facade :header "Facade.h"
          (facade FFacade @target target :target-storage reference (method get int32))))",
                      {{"target",
                        ctx.cpp_types.intern(
                            "FTarget", {ctx.cpp_types.dependency("FTarget", "Project/Target.h")})}})
                      .value()};

    auto const files{render_test_manifest(ctx, manifest).value()};
    ASSERT_EQ(files.size(), 1);
    expect_contains_all(files[0].content,
                        {"FFacade(FTarget& new_target)",
                         ": target{new_target}",
                         "return target.get();",
                         "FTarget& target;"});
    EXPECT_FALSE(files[0].content.contains("bind("));
}

TEST(Generator, AppliesFacadePreludeSettings) {
    TestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
        (schema facade :header "Facade.h" :prelude ("class FFacadeForward;")
          (facade FFacade FTarget target (method reset void))))")
                      .value()};

    auto const files{render_test_manifest(ctx, manifest).value()};
    ASSERT_EQ(files.size(), 1);
    EXPECT_TRUE(files[0].content.contains("class FFacadeForward;"));
}

TEST(Generator, AcceptsCrLfOutputInventory) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() / "lispb-crlf-inventory-test"};
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    auto const files{std::vector<GeneratedFile>{{"Generated/Value.h", "value\n"}}};

    ASSERT_FALSE(publish_files(output_diagnostics, files, directory, directory).value);
    {
        std::ofstream inventory{directory / ".lispb-outputs", std::ios::binary};
        inventory << "lispb-outputs-v3\r\nGenerated/Value.h\tfixture\r\n";
    }
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::current);
    std::filesystem::remove_all(directory, ignored);
}

TEST(Generator, FormatsOptedInOutputBeforeWritingAndChecking) {
    Strings output_strings;
    Diagnostics output_diagnostics{output_strings};
    auto const directory{std::filesystem::temp_directory_path() /
                         "sandbox codegen formatting test"};
    std::filesystem::create_directories(directory);
    {
        std::ofstream style{directory / ".clang-format"};
        style << "BasedOnStyle: LLVM\nIndentWidth: 4\nLineEnding: CRLF\n";
    }
    auto const files{
        std::vector<GeneratedFile>{{"Generated/Value.h", "struct Value{int number;};\n", true}}};
    ASSERT_FALSE(publish_files(output_diagnostics, files, directory, directory).value);
    auto const destination{directory / "Generated/Value.h"};
    auto read = [&] {
        std::ifstream input{destination, std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    };
    EXPECT_TRUE(read().contains("    int number;"));
    EXPECT_EQ(read().find('\r'), std::string::npos);
    auto const timestamp{std::filesystem::last_write_time(destination)};
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::current);
    EXPECT_EQ(std::filesystem::last_write_time(destination), timestamp);
    {
        std::ofstream output{destination, std::ios::binary};
        output << files.front().content;
    }
    EXPECT_EQ(check_files(output_diagnostics, files, directory).value(), ArtifactStatus::stale);
    EXPECT_EQ(read(), files.front().content);
    {
        std::ofstream style{directory / ".clang-format"};
        style << "InvalidFormatterOption: true\n";
    }
    EXPECT_NE(publish_files(output_diagnostics, files, directory, directory).value, 0u);
    EXPECT_EQ(read(), files.front().content);
    std::filesystem::remove(destination);
    std::filesystem::remove(directory / "Generated");
    std::filesystem::remove(directory / ".clang-format");
    std::filesystem::remove(directory / ".lispb-outputs");
    std::filesystem::remove(directory);
}

} // namespace
} // namespace lispb::cpp
