#include "temporary_project.h"

#include <lispb/compiled_target.h>
#include <lispb/compiler.h>
#include <lispb/output.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/strings.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/tokens.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <stdexcept>

namespace lispb {
namespace {

TEST(Compiler, RecompilesChangedSourcesAndRetainsProjectAndOverlays) {
    test_support::TemporaryProject files{"compiler", "recompile"};
    files.write("types.lispb", "");
    files.write("project.lispb", R"((lispb-project :language-version 0b10 :project-root "."
      (module registry "types.lispb") (module test "values.lispb" :types registry
        :output-root (project-path "generated"))))");
    files.write("values.lispb", R"((schema values :header "Values.h" (record Before
    (projections (cpp)))))");

    Compiler compiler;
    auto const project{load_project(compiler.sources(), files.path("project.lispb"))};
    auto const target{*project.find_module("test")};
    auto const compile_text{[&] {
        auto const& output{compiler.compile(project, target).compilation};
        return output.text(output.artifacts.front());
    }};
    EXPECT_TRUE(compile_text().contains("struct Before"));

    files.write("values.lispb", R"((schema values :header "Values.h" (record After
    (projections (cpp)))))");
    auto const changed{compile_text()};
    auto const form_count{compiler.forms().count()};
    auto const token_count{compiler.tokens().count()};
    EXPECT_TRUE(changed.contains("struct After"));
    EXPECT_EQ(compile_text(), changed);
    EXPECT_EQ(compiler.forms().count(), form_count);
    EXPECT_EQ(compiler.tokens().count(), token_count);
    EXPECT_TRUE(compiler.analyze(project, target).compilation.artifacts.empty());

    static_cast<void>(
        compiler.sources().overlay(files.path("values.lispb"),
                                   R"((schema values :header "Values.h" (record Unsaved
    (projections (cpp)))))"));
    EXPECT_TRUE(compile_text().contains("struct Unsaved"));
    EXPECT_EQ(project.module_name(target), "test");
    EXPECT_FALSE(std::filesystem::exists(files.path("generated/Values.h")));
}

TEST(Compiler, RejectsUnknownDocumentationRootDuringGeneration) {
    test_support::TemporaryProject files{"compiler", "unknown-root"};
    files.write("project.lispb", R"(
        (lispb-project :language-version 2 :project-root "."
          (module test "values.lispb" :artifact ("REFERENCE.md" (missing))))
    )");
    files.write("values.lispb", R"(
        (schema values :header "Values.h" (record Value (projections (cpp))))
    )");

    Compiler compiler;
    auto const project{load_project(compiler.sources(), files.path("project.lispb"))};
    auto const target{*project.find_module("test")};
    compiler.analyze(project, target);
    compiler.lower();

    try {
        compiler.generate(project, target);
        FAIL() << "Expected generation to reject the unknown documentation root";
    } catch (std::invalid_argument const& error) {
        EXPECT_STREQ(error.what(), "Unknown documentation root: missing");
    }
}

TEST(Compiler, RoutesExpandedDeclarationsFromOneSourceToBothOutputs) {
    test_support::TemporaryProject files{"compiler", "mixed"};
    files.write("macros.lispb", "(defmacro keep (value) value) (export keep)");
    files.write("project.lispb", R"(
        (defmacro keep (value) value)
        (keep (lispb-project :language-version (+ 01 1) :project-root "."
          (module macros "macros.lispb") (module mixed "mixed.lispb" :imports (macros) :output-root (project-path "generated"))))
    )");
    files.write("mixed.lispb", R"(
        (import macros keep)
        (keep (schema values :header "Values.h" (record Value (projections (cpp)))))
        (keep (schema other :header "Other.h" (record Other (projections (cpp)))))
    )");

    Compiler compiler;
    auto const path{files.path("project.lispb")};
    auto const first{load_project(compiler.sources(), path)};
    auto const project{load_project(compiler.sources(), path)};
    EXPECT_EQ(first.find_module("mixed"), project.find_module("mixed"));
    auto const target{*project.find_module("mixed")};
    EXPECT_THROW(compiler.lower(), std::logic_error);
    auto& output{compiler.analyze(project, target)};
    EXPECT_THROW(compiler.generate(project, target), std::logic_error);
    EXPECT_TRUE(output.compilation.artifacts.empty());
    compiler.lower();
    EXPECT_TRUE(output.compilation.artifacts.empty());
    compiler.generate(project, target);
    ASSERT_EQ(output.compilation.artifacts.size(), 2u);
    publish(output.compilation, output.publication);
    EXPECT_TRUE(files.read("generated/Values.h").contains("struct Value"));
    EXPECT_TRUE(files.read("generated/Other.h").contains("struct Other"));
    compiler.lower();
    compiler.generate(project, target);
    ASSERT_EQ(output.compilation.artifacts.size(), 2u);
    EXPECT_EQ(compare_artifacts(output.compilation, output.publication).status,
              ArtifactStatus::current);

    output.publication.output_root = files.path("collision");
    output.compilation.add_text("Values.h", {});
    EXPECT_THROW(publish(output.compilation, output.publication), std::invalid_argument);
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/Values.h")));
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/Other.h")));
}

}
}
