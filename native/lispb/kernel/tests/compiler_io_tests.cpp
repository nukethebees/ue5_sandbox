#include "../../tests/temporary_project.h"
#include "file_lowering.h"
#include "semantic_analysis.h"

#include <lispb/compilation.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/generator.h>
#include <lispb/kernel/document.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::kernel {
namespace {

constexpr std::string_view kernel_source = R"(
(kernel-module arithmetic
  (emit
    (header "ArrayKernels.h")
    (source "ArrayKernels.cpp")
    (header-include "ArrayKernels.h")
    (namespace ioj))
  (type-set numeric float)
  (map multiply
    (types numeric)
    (operand lhs array)
    (operand rhs scalar)
    (output out)
    (expression `(* lhs rhs))
    (variants
      (out-of-place multiply))))
)";

using lispb::test_support::TemporaryProject;

auto compile(TemporaryProject const& project, std::vector<std::filesystem::path> const& inputs)
    -> int {
    auto const root{project.path({})};
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    Document document{strings};
    lispb::cpp::CppTypes types{strings};
    lispb::cpp::CppIR cpp{strings, types};
    lispb::Compilation compilation;
    std::vector<lispb::SourceFileId> files;
    for (auto const& input : inputs) {
        files.push_back(sources.add(input.generic_string(), project.read(input)));
    }
    for (auto file : files) {
        analyze_declarations(syntax, document, file, lispb::expand_source(syntax, file));
    }
    std::vector<ModuleAnalysis> analyses;
    auto const count{document.modules.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        analyses.push_back(analyze(syntax, document, ModuleId{index}));
    }
    std::vector<lispb::cpp::CppFileId> lowered;
    for (auto const& analysis : analyses) {
        lowered.append_range(lower_files(cpp, document, analysis));
    }
    auto rendered{lispb::cpp::render_files(cpp, lowered)};
    lispb::cpp::format_files(rendered, root / "generated");
    for (auto& artifact : rendered) {
        compilation.add_text(std::move(artifact.path), std::move(artifact.content));
    }
    for (auto artifact : compilation.artifacts) {
        compilation.owners.push_back(compilation.path(artifact).generic_string());
    }
    lispb::PublicationOptions options{
        .path_base = root / "generated",
        .output_root = root / "generated",
        .entry = "fixture",
    };
    options.entry_registries.emplace("fixture", "");
    return lispb::publish(compilation, options);
}

TEST(KernelCompiler, WritesKernelHeaderSourceAndInventory) {
    TemporaryProject project{"kernel", "outputs"};
    project.write("array_math.lispb", kernel_source);
    ASSERT_EQ(compile(project, {"array_math.lispb"}), 0);
    EXPECT_TRUE(
        project.read("generated/ArrayKernels.h").contains("multiply(std::span<float const>"));
    EXPECT_TRUE(project.read("generated/ArrayKernels.cpp").contains("lhs[i] * rhs"));
    EXPECT_TRUE(project.read("generated/.lispb-outputs").contains("ArrayKernels.cpp"));
}

TEST(KernelCompiler, ValidationDoesNotProduceArtifacts) {
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    Document document{strings};
    lispb::cpp::CppTypes types{strings};
    lispb::cpp::CppIR cpp{strings, types};
    lispb::Compilation compilation;
    auto const file{sources.add("array_math.lispb", kernel_source)};
    analyze_declarations(syntax, document, file, lispb::expand_source(syntax, file));
    EXPECT_EQ(analyze(syntax, document, ModuleId{0}).module, ModuleId{0});
    EXPECT_TRUE(compilation.artifacts.empty());
}

TEST(KernelCompiler, RejectsOutputCollisionsAcrossInputs) {
    TemporaryProject project{"kernel", "duplicate-outputs"};
    project.write("first.lispb", kernel_source);
    auto other{std::string{kernel_source}};
    other.replace(other.find("arithmetic"), std::string_view{"arithmetic"}.size(), "second");
    project.write("second.lispb", other);

    try {
        static_cast<void>(compile(project, {"first.lispb", "second.lispb"}));
        FAIL() << "Expected an output path collision";
    } catch (lispb::SourceError const& error) {
        EXPECT_TRUE(std::string_view{error.what()}.contains(
            "duplicate generated output path 'ArrayKernels.h'"));
    }
}

TEST(KernelCompiler, EmitsReferenceTestsWhenRequested) {
    TemporaryProject project{"kernel", "reference-tests"};
    auto source{std::string{kernel_source}};
    source.insert(source.find("    (header-include"), "    (tests \"ArrayKernelsTests.cpp\")\n");
    project.write("array_math.lispb", source);

    ASSERT_EQ(compile(project, {"array_math.lispb"}), 0);
    EXPECT_TRUE(project.read("generated/ArrayKernels.h").contains("std::span<float const>"));
    EXPECT_TRUE(project.read("generated/ArrayKernelsTests.cpp").contains("TEST("));
    EXPECT_TRUE(project.read("generated/.lispb-outputs").contains("ArrayKernelsTests.cpp"));
}

}
}
