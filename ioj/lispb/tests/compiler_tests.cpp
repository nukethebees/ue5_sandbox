#include "temporary_project.h"

#include <lispb/compiler.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace lispb {
namespace {

TEST(Compiler, RecompilesChangedSourcesAndRetainsStringsAndOverlays) {
    test_support::TemporaryProject files{"compiler", "recompile"};
    files.write("values.lispb", R"(
(record Before)

(export-cpp (header "Values.h" Before))
)");

    Compiler compiler;
    std::filesystem::path const sources[]{"values.lispb"};
    auto const base{files.path({})};
    auto const before{compiler.compile(sources, base)};
    ASSERT_TRUE(before);
    auto const& original{*before};
    auto const& strings{compiler.sources().strings()};
    auto const before_name{strings.find("Before")};
    ASSERT_NE(before_name, StringId{});

    files.write("values.lispb", R"(
(record After)

(export-cpp (header "Values.h" After))
)");
    auto const compile_text = [&] {
        auto compiled{compiler.compile(sources, base).value()};
        return std::string{compiled.text(compiled.artifacts.front())};
    };
    auto const changed{compile_text()};
    EXPECT_EQ(strings.view(before_name), "Before");
    EXPECT_TRUE(original.text(original.artifacts.front()).contains("struct Before"));
    EXPECT_TRUE(changed.contains("struct After"));
    EXPECT_EQ(compile_text(), changed);

    auto const path{files.path("values.lispb")};
    auto const overlay{compiler.sources().overlay(compiler.diagnostics(), path, R"(
(record Unsaved)

(export-cpp (header "Values.h" Unsaved))
)")};
    ASSERT_EQ(overlay.value, 0u);
    EXPECT_TRUE(compile_text().contains("struct Unsaved"));

    files.write("values.lispb", R"(
(record Saved)

(export-cpp (header "Values.h" Saved))
)");
    EXPECT_TRUE(compile_text().contains("struct Unsaved"));

    auto const replacement{compiler.sources().overlay(compiler.diagnostics(), path, R"(
(record Replacement)

(export-cpp (header "Values.h" Replacement))
)")};
    ASSERT_EQ(replacement.value, 0u);
    EXPECT_TRUE(compile_text().contains("struct Replacement"));

    EXPECT_FALSE(std::filesystem::exists(files.path("Values.h")));
}

TEST(Compiler, ScansAllFilesBeforeParsingAndClearsDiagnosticsOnRetry) {
    test_support::TemporaryProject files{"compiler", "passes"};
    files.write("first.lispb", ")");
    files.write("last.lispb", "1e9999");
    Compiler compiler;
    auto& diagnostics{compiler.diagnostics()};
    std::filesystem::path const sources[]{"first.lispb", "last.lispb"};
    auto const base{files.path({})};
    auto lexical{compiler.compile(sources, base)};
    ASSERT_FALSE(lexical);
    EXPECT_EQ(diagnostics.kind(lexical.error()), DiagnosticKind::float64_literal_out_of_range);
    files.write("last.lispb", "");
    auto syntax{compiler.compile(sources, base)};
    ASSERT_FALSE(syntax);
    EXPECT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics.kind(syntax.error()), DiagnosticKind::expected_expression);
    files.write("first.lispb", "");
    EXPECT_TRUE(compiler.compile(sources, base));
    EXPECT_EQ(diagnostics.size(), 0u);
}

TEST(Compiler, RendersNestedMacroExpansionsAfterCompilationFails) {
    test_support::TemporaryProject files{"compiler", "macro-trace"};
    files.write("macros.lispb",
                "(defmacro inner () 1)\n"
                "(defmacro outer () '(inner))\n"
                "(export outer)");
    files.write("entry.lispb", "(import macros outer)\n(outer)");

    Compiler compiler;
    auto& diagnostics{compiler.diagnostics()};
    std::filesystem::path const sources[]{"entry.lispb", "macros.lispb"};
    auto const result{compiler.compile(sources, files.path({}))};
    ASSERT_FALSE(result);

    auto const messages{diagnostics.render(compiler.sources(), compiler.expansions())};
    ASSERT_EQ(messages.size(), 1u);
    EXPECT_EQ(messages.front(),
              "macros.lispb:1:20: error: macro must return syntax\n"
              "  macro 'inner' defined at macros.lispb:1:20\n"
              "  expanded at macros.lispb:2:21\n"
              "  macro 'outer' defined at macros.lispb:2:20\n"
              "  expanded at entry.lispb:2:1");
}

TEST(Compiler, RejectsUnknownDocumentationRoot) {
    test_support::TemporaryProject files{"compiler", "unknown-root"};
    files.write("values.lispb", R"(
(record Value)

(export-cpp (header "Values.h" Value))
)");

    Compiler compiler;
    std::filesystem::path const sources[]{"values.lispb"};
    std::string_view const roots[]{"missing"};
    auto failed{compiler.compile(sources, files.path({}), "REFERENCE.md", roots)};
    ASSERT_FALSE(failed);
    EXPECT_EQ(compiler.diagnostics().kind(failed.error()),
              DiagnosticKind::unknown_documentation_root);
}

TEST(Compiler, RoutesExpandedDeclarationsFromOneSourceToBothOutputs) {
    test_support::TemporaryProject files{"compiler", "mixed"};
    files.write("macros.lispb", "(defmacro keep (value) value) (export keep)");
    files.write("mixed.lispb", R"(
        (import macros keep)
(keep (record Value)) (keep (export-cpp (header "Values.h" Value)))
(keep (record Other)) (keep (export-cpp (header "Other.h" Other)))
    )");

    Compiler compiler;
    std::filesystem::path const sources[]{"mixed.lispb", "macros.lispb"};
    PublicationOptions publication{
        .path_base = files.path({}), .output_root = files.path("generated"), .entry = "mixed"};
    auto const compiled{compiler.compile(sources, publication.path_base).value()};
    ASSERT_EQ(compiled.artifacts.size(), 2u);
    ASSERT_EQ(publish(compiler.diagnostics(), compiled, publication).value, 0u);
    EXPECT_TRUE(files.read("generated/Values.h").contains("struct Value"));
    EXPECT_TRUE(files.read("generated/Other.h").contains("struct Other"));

    auto output{compiler.compile(sources, publication.path_base).value()};
    ASSERT_EQ(output.artifacts.size(), 2u);
    EXPECT_EQ(compare_artifacts(compiler.diagnostics(), output, publication).value().status,
              ArtifactStatus::current);

    publication.output_root = files.path("collision");
    output.add_text("Values.h", {});
    auto failure{publish(compiler.diagnostics(), output, publication)};
    ASSERT_NE(failure.value, 0U);
    EXPECT_EQ(compiler.diagnostics().kind(failure),
              DiagnosticKind::duplicate_or_reserved_generated_output_path);
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/Values.h")));
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/Other.h")));
}

}
}
