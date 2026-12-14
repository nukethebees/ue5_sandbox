#include "temporary_project.h"

#include <lispb/compiled_target.h>
#include <lispb/compiler.h>
#include <lispb/compiler_storage.h>
#include <lispb/output.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/strings.h>
#include <material_gen/CompiledMaterial.h>

#include <gtest/gtest.h>

#include <filesystem>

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
    auto& storage{compiler.storage()};
    auto const project{load_project(storage.syntax, files.path("project.lispb"))};
    auto const target{*project.find_module("test")};
    auto const compile_text{[&] {
        auto const& output{compiler.compile(project, target, files.path("build")).compilation};
        return output.text(output.artifacts.front());
    }};
    EXPECT_TRUE(compile_text().contains("struct Before"));

    files.write("values.lispb", R"((schema values :header "Values.h" (record After
    (projections (cpp)))))");
    auto const changed{compile_text()};
    EXPECT_TRUE(changed.contains("struct After"));
    EXPECT_EQ(compile_text(), changed);
    EXPECT_TRUE(
        compiler.analyze(project, target, files.path("build")).compilation.artifacts.empty());

    static_cast<void>(storage.sources.overlay(files.path("values.lispb"),
                                              R"((schema values :header "Values.h" (record Unsaved
    (projections (cpp)))))"));
    EXPECT_TRUE(compile_text().contains("struct Unsaved"));
    EXPECT_EQ(project.module_name(target), "test");
    EXPECT_FALSE(std::filesystem::exists(files.path("generated/Values.h")));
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
        (keep (material M_Test (asset "/Game/Generated/Materials/M_Test") (domain ui) (blend additive)
          (emissive '(float3 1 1 1))))
    )");

    Compiler compiler;
    auto project{load_project(compiler.storage().syntax, files.path("project.lispb"))};
    auto const target{*project.find_module("mixed")};
    EXPECT_THROW(compiler.lower(), std::logic_error);
    auto& output{compiler.analyze(project, target, files.path("build"))};
    EXPECT_THROW(compiler.generate(), std::logic_error);
    EXPECT_TRUE(output.compilation.artifacts.empty());
    compiler.lower();
    EXPECT_TRUE(output.compilation.artifacts.empty());
    compiler.generate();
    ASSERT_EQ(output.compilation.artifacts.size(), 2u);
    EXPECT_EQ(publish(output.compilation, output.publication), 0);
    EXPECT_TRUE(files.read("generated/Values.h").contains("struct Value"));
    auto bytes{files.read("generated/M_Test.smat")};
    auto material{material_synth::deserialize(
        {reinterpret_cast<std::uint8_t const*>(bytes.data()), bytes.size()})};
    ASSERT_TRUE(material.has_value());
    EXPECT_EQ(material->strings().view(material->material().get().settings.name), "M_Test");
    compiler.lower();
    compiler.generate();
    ASSERT_EQ(output.compilation.artifacts.size(), 2u);
    EXPECT_EQ(compare_artifacts(output.compilation, output.publication), 0);

    output.publication.output_root = files.path("collision");
    output.compilation.add_binary("Values.h", {});
    EXPECT_THROW(static_cast<void>(publish(output.compilation, output.publication)),
                 std::invalid_argument);
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/Values.h")));
    EXPECT_FALSE(std::filesystem::exists(files.path("collision/M_Test.smat")));
}

}
}
