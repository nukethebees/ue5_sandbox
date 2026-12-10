#include "../../tests/temporary_project.h"
#include "parser.h"
#include "renderer.h"

#include <codegen/ast/cpp_ir.h>
#include <codegen/ast/cpp_types.h>
#include <codegen/generator.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <kernel_codegen/document.h>
#include <lispb/compilation.h>
#include <lispb/diagnostics.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace kernel_codegen {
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
    lispb::codegen::sexpr::Sources sources{strings, diagnostics};
    lispb::codegen::sexpr::Syntax syntax{strings, sources};
    detail::Document document{strings};
    lispb::codegen::CppTypes types{strings};
    lispb::codegen::CppIR cpp{strings, types};
    lispb::Compilation compilation;
    std::vector<lispb::codegen::sexpr::SourceFileId> files;
    for (auto const& input : inputs) {
        files.push_back(sources.add(input.generic_string(), project.read(input)));
    }
    for (auto file : files) {
        detail::parse(syntax, document, file, lispb::codegen::sexpr::expand_source(syntax, file));
    }
    std::vector<detail::ModuleAnalysis> analyses;
    auto const count{document.modules.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        analyses.push_back(detail::analyze(syntax, document, detail::ModuleId{index}));
    }
    std::vector<lispb::codegen::CppFileId> lowered;
    for (auto const& analysis : analyses) {
        lowered.append_range(detail::lower_files(cpp, document, analysis));
    }
    for (auto& artifact : lispb::codegen::render_files(cpp, lowered)) {
        compilation.add_text(
            std::move(artifact.path), std::move(artifact.content), artifact.format_generated);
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
    lispb::codegen::sexpr::Sources sources{strings, diagnostics};
    lispb::codegen::sexpr::Syntax syntax{strings, sources};
    detail::Document document{strings};
    lispb::codegen::CppTypes types{strings};
    lispb::codegen::CppIR cpp{strings, types};
    lispb::Compilation compilation;
    auto const file{sources.add("array_math.lispb", kernel_source)};
    detail::parse(syntax, document, file, lispb::codegen::sexpr::expand_source(syntax, file));
    EXPECT_EQ(detail::analyze(syntax, document, detail::ModuleId{0}).module, detail::ModuleId{0});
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
    } catch (lispb::codegen::sexpr::SourceError const& error) {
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
