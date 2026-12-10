#include "../../tests/temporary_project.h"
#include "../../tests/text_expectations.h"
#include "lowering.h"
#include "semantic_analysis.h"

#include <lispb/compilation.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/format_expansion.h>
#include <lispb/generator.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/slate/document.h>
#include <lispb/strings.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::slate {
using lispb::test_support::expect_contains_all;
namespace {

using lispb::test_support::TemporaryProject;

auto compile(TemporaryProject const& project,
             std::vector<std::filesystem::path> const& inputs,
             bool const check = false) -> int {
    auto const root{project.path({})};
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    Document document;
    lispb::cpp::CppTypes types{strings};
    lispb::cpp::CppIR ir{strings, types};
    lispb::Compilation compilation;
    std::vector<std::string> paths;
    for (auto const& input : inputs) {
        auto file{sources.load(root / input, input.generic_string())};
        analyze_declarations(syntax, lispb::expand_source(syntax, file), document);
        paths.resize(document.declarations.size(), input.generic_string());
    }
    std::vector<lispb::cpp::CppFileId> lowered;
    auto const count{paths.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        lowered.push_back(lower(paths[index], sources, document, DeclarationId{index}, ir));
    }
    auto rendered{lispb::cpp::render_files(ir, lowered)};
    lispb::cpp::format_files(rendered, root / "generated");
    for (auto& artifact : rendered) {
        compilation.add_text(std::move(artifact.path), std::move(artifact.content));
    }
    for (auto artifact : compilation.artifacts) {
        compilation.owners.push_back(compilation.path(artifact).generic_string());
    }
    lispb::PublicationOptions options{
        .path_base = root / "generated", .output_root = root / "generated", .entry = "fixture"};
    options.entry_registries.emplace("fixture", "");
    return check ? lispb::compare_artifacts(compilation, options)
                 : lispb::publish(compilation, options);
}

auto expand(TemporaryProject const& project, std::vector<std::filesystem::path> const& inputs)
    -> std::string {
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    std::string result;
    for (auto const& input : inputs) {
        auto file{sources.load(project.path(input), input.generic_string())};
        if (!result.empty()) {
            result += '\n';
        }
        result += lispb::format_expansion(syntax, lispb::expand_source(syntax, file));
    }
    return result;
}

TEST(SlateCompiler, WritesMultipleOwnersAndQualifiedOutputPaths) {
    TemporaryProject project{"slate", "multiple-owners"};
    project.write("panels.lispb", R"(
(widget-class SFirstPanel
  (function Build
    (params)
    (SButton)))
(widget-class Example::SSecondPanel
  (function Build
    (params)
    (SImage)))
(widget-library Example::Images (function Build (params) (SImage)))
)");

    ASSERT_EQ(compile(project, {"panels.lispb"}), 0);
    EXPECT_TRUE(project.read("generated/SFirstPanel.slate.generated.h")
                    .contains("struct SFirstPanelBuilder"));
    auto const qualified_output{project.read("generated/Example/SSecondPanel.slate.generated.h")};
    expect_contains_all(
        qualified_output,
        {"namespace SlateGenerated::Example", "using ThisClass = ::Example::SSecondPanel;"});

    EXPECT_TRUE(
        project.read("generated/Example/Images.slate.generated.h").contains("inline auto Build()"));

    auto const inventory{project.read("generated/.lispb-outputs")};
    expect_contains_all(inventory,
                        {"SFirstPanel.slate.generated.h",
                         "Example/SSecondPanel.slate.generated.h",
                         "Example/Images.slate.generated.h"});
}

TEST(SlateCompiler, RejectsDuplicateOwnersAcrossInputs) {
    TemporaryProject project{"slate", "duplicate-owners"};
    auto const source{R"(
(widget-class SPanel
  (function Build
    (params)
    (SButton)))
)"};
    project.write("first.lispb", source);
    project.write("second.lispb", source);

    try {
        static_cast<void>(compile(project, {"first.lispb", "second.lispb"}));
        FAIL() << "Expected duplicate owner to be rejected";
    } catch (lispb::SourceError const& error) {
        EXPECT_TRUE(std::string{error.what()}.contains("duplicate widget declaration 'SPanel'"));
    }
}

TEST(SlateCompiler, ExpansionPreservesOpaqueRawMacroArguments) {
    TemporaryProject project{"slate", "raw-macro-expansion"};
    project.write("raw.lispb", R"lisp(
(defmacro passthrough (value) value)
(passthrough #cpp{if ($value) {
    use("C:\\generated");
}}cpp#)
)lisp");

    EXPECT_EQ(expand(project, {"raw.lispb"}),
              "#cpp{if ($value) {\n"
              "    use(\"C:\\\\generated\");\n"
              "}}cpp#\n");
}

auto compile_error(TemporaryProject const& project,
                   std::vector<std::filesystem::path> inputs = {"panel.lispb"}) -> std::string {
    try {
        static_cast<void>(compile(project, std::move(inputs)));
    } catch (std::exception const& error) {
        return error.what();
    }
    return {};
}

struct InvalidMacroCase {
    char const* name;
    std::string_view source;
    std::string_view expected;
};

using InvalidSlateMacro = ::testing::TestWithParam<InvalidMacroCase>;

TEST_P(InvalidSlateMacro, RejectsInvalidMacroDeclarationsAndInvocations) {
    auto const& test{GetParam()};
    TemporaryProject project{"slate", test.name};
    project.write("panel.lispb", test.source);
    EXPECT_TRUE(compile_error(project).contains(test.expected)) << test.source;
}

constexpr InvalidMacroCase invalid_macro_cases[]{
    {"DuplicateMacro",
     "(defmacro thing () `(SImage)) (defmacro thing () (SButton))",
     "duplicate binding"},
    {"DuplicateParameter", "(defmacro thing (x x) `(SImage))", "duplicate macro parameter"},
    {"UnknownParameter", "(defmacro thing (x) `(SImage :Image ,missing)) (thing arg)", "unbound"},
    {"BuiltinName", "(defmacro gensym () `(SImage))", "built-in form"},
    {"UppercaseName", "(defmacro Thing () `(SImage))", "lowercase letter"},
    {"WrongArity", "(defmacro thing (x) x) (thing)", "expects 1 arguments"},
    {"DirectRecursion", "(defmacro thing () `(thing)) (thing)", "recursive macro expansion"},
    {"IndirectRecursion",
     "(defmacro first () `(second)) (defmacro second () `(first)) (first)",
     "recursive macro expansion"},
    {"NestedInclude",
     "(widget-class SPanel (include \"Other.lispb\"))",
     "top-level source declarations"},
    {"UnboundUnquote", ",missing", "outside quasiquote"}};
INSTANTIATE_TEST_SUITE_P(SlateCompiler,
                         InvalidSlateMacro,
                         ::testing::ValuesIn(invalid_macro_cases),
                         [](auto const& info) { return info.param.name; });

TEST(SlateCompiler, ReportsMacroDefinitionAndInvocationForSemanticErrors) {
    TemporaryProject project{"slate", "macro-diagnostics"};
    project.write("panel.lispb", R"(
(defmacro broken (child) `(vbox (auto :halign sideways ,child)))

(widget-class SPanel (function Build (params) (broken (SImage))))
)");
    auto const error{compile_error(project)};
    expect_contains_all(error, {"panel.lispb:2:", "expanded at", "panel.lispb:4:"});
}

TEST(SlateCompiler, IsolatesMacrosBetweenInputs) {
    TemporaryProject project{"slate", "macro-isolation"};
    project.write("panel.lispb", R"(
(defmacro builder () `(function Build (params) (SImage)))
(widget-class SPanel (builder))
)");
    project.write("other.lispb", "(widget-class SOther (builder))");
    EXPECT_TRUE(compile_error(project, {"panel.lispb", "other.lispb"})
                    .contains("expected 'function' declaration"));
}

TEST(SlateCompiler, ExpansionPreservesStringsKeywordsAndSourceOrder) {
    TemporaryProject project{"slate", "expand-roundtrip"};
    std::string const first{R"(
(widget-library First
  (function Build (params)
    (SButton :Text (loc "Context" "Key" "Quotes: \" Backslash: \\ Newline: \n Tab: \t Return: \r")
      :Padding (0 0 0 10))))
)"};
    std::string const second{R"((widget-library Second (function Build (params) (SImage))))"};
    project.write("first.lispb", first);
    project.write("second.lispb", second);
    auto const expanded{expand(project, {"first.lispb", "second.lispb"})};
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    auto const expected_file{sources.add("expected", first + second)};
    auto const actual_file{sources.add("expanded", expanded)};
    auto const expected{lispb::lex(syntax, expected_file)};
    auto const actual{lispb::lex(syntax, actual_file)};
    ASSERT_EQ(actual.count, expected.count);
    auto const count{expected.count};
    for (std::size_t index{}; index < count; ++index) {
        auto const actual_token{lispb::TokenId{actual.offset + static_cast<std::uint32_t>(index)}};
        auto const expected_token{
            lispb::TokenId{expected.offset + static_cast<std::uint32_t>(index)}};
        EXPECT_EQ(syntax.kind(actual_token), syntax.kind(expected_token));
        EXPECT_EQ(syntax.text(actual_token), syntax.text(expected_token));
    }
}

TEST(SlateCompiler, ExpansionCanInspectSemanticallyInvalidTrees) {
    TemporaryProject project{"slate", "expand-invalid-tree"};
    project.write("panel.lispb", R"(
(defmacro bad () `(assign image_ SImage))
(widget-library Images (function Build (params) (bad)))
)");
    EXPECT_TRUE(expand(project, {"panel.lispb"}).contains("(assign image_ SImage)"));
    EXPECT_TRUE(compile_error(project).contains("requires a widget-class host"));
}

}
}
