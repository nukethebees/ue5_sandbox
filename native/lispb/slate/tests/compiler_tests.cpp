#include "../../tests/text_expectations.h"
#include "lowering.h"
#include "semantic_analysis.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/slate/document.h>
#include <lispb/slate/indices.h>
#include <lispb/strings.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::slate {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

struct TestDocument {
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    Document document;
    lispb::cpp::CppTypes types{strings};
    lispb::cpp::CppIR ir{strings, types};

    explicit TestDocument(std::string_view const source) {
        auto const file{sources.add("test.lispb", source)};
        analyze_declarations(syntax, lispb::expand_source(syntax, file), document);
    }
    auto render(std::uint32_t const index = 0) -> std::string {
        return lispb::cpp::CppRenderer{ir}.render(
            lower("test.lispb", sources, document, DeclarationId{index}, ir));
    }
};

auto parse_source(std::string_view const source) -> TestDocument {
    return TestDocument{source};
}

auto parse_error(std::string_view const source) -> std::string {
    try {
        [[maybe_unused]] auto document{parse_source(source)};
    } catch (lispb::SourceError const& error) {
        return error.what();
    }
    return {};
}

TEST(SlateDsl, LibrariesRenderInlineFunctionsWithExplicitParameters) {
    auto document{parse_source(R"(
(widget-library Example::Controls
  (function Empty (params) (SBox))
  (function Build
    (params (value label) (callback clicked) (existing content) (factory make_child))
    (let ((padding (0 4)))
      (vbox
        (auto :padding padding (SButton :Text label :OnClicked (callback clicked)))
        (auto (existing content))
        (auto (call make_child label))))))
(widget-class SOwner
  (function Build (params) (assign image_ SImage)))
)")};
    ASSERT_EQ(document.document.declarations.size(), 2);
    auto const output{document.render()};
    expect_contains_all(
        output,
        {"namespace SlateGenerated::Example::Controls {",
         "inline auto Empty()",
         "inline auto Build(auto&& label, auto&& clicked, auto&& content, auto&& make_child)",
         ".OnClicked_Lambda(std::forward<decltype(clicked)>(clicked))",
         "make_child(label)"});
    expect_contains_none(output, {"ThisClass", "self_"});
    EXPECT_TRUE(document.render(1).contains("SAssignNew(self_.image_"));
}

TEST(SlateDsl, LibrariesRejectHostDependentForms) {
    for (auto const body : {"(assign image_ SImage)",
                            "(SButton :OnClicked (uobject clicked))",
                            "(SButton :Text (method label))"}) {
        auto const source{std::string{"(widget-library Controls (function Build (params) "} + body +
                          "))"};
        EXPECT_TRUE(parse_error(source).contains("requires a widget-class host"));
    }
}

TEST(SlateDsl, ExplicitParametersDetermineSignatureAndRoles) {
    auto document{parse_source(R"(
(widget-class FOwner
  (function Build
    (params
      (value label)
      (factory make_child)
      (existing supplied_child)
      (callback on_clicked))
    (vbox
      (auto (call make_child label))
      (auto (call make_child label))
      (auto (existing supplied_child))
      (auto (SButton :Text label :OnClicked (callback on_clicked))))))
)")};

    ASSERT_EQ(document.document.declarations.size(), 1);
    auto const output{document.render()};
    EXPECT_TRUE(
        output.contains("auto Build(auto&& label, auto&& make_child, auto&& supplied_child, "
                        "auto&& on_clicked)"));
    EXPECT_NE(output.find("make_child(label)"), output.rfind("make_child(label)"));
    EXPECT_TRUE(output.contains(".Text(label)"));
}

TEST(SlateDsl, DirectEvaluatedAndMacroNumericPropertiesAgree) {
    auto direct{parse_source(R"(
(widget-library Example
  (function Build (params)
    (vbox (auto :padding (010 -0b10)
      (SBox :WidthOverride 16777217f32 :HeightOverride +1e2f64)))))
)")};
    auto evaluated{parse_source(R"(
(widget-library Example
  (function Build (params)
    (vbox (auto :padding ((+ 0b1000 2) (- 2))
      (SBox :WidthOverride (+ 16777216f32 1e0f32) :HeightOverride (+ 9e1 1e1f64))))))
)")};
    auto macro{parse_source(R"(
(defmacro box ()
  `(SBox :WidthOverride ,(+ 16777216f32 1e0f32) :HeightOverride ,(+ 9e1 1e1f64)))
(widget-library Example
  (function Build (params)
    (vbox (auto :padding (0xa -0b10) (box)))))
)")};
    for (auto const& output : {direct.render(), evaluated.render(), macro.render()}) {
        expect_contains_all(
            output,
            {"FMargin{10.0f, -2.0f}", ".WidthOverride(16777216.0f)", ".HeightOverride(100.0)"});
    }
}

TEST(SlateDsl, RejectsInvalidNumericPropertiesDuringLexing) {
    for (auto const literal : {"0o10", "0b102", "1e+f32", "5.0f", "1e100f32"}) {
        SCOPED_TRACE(literal);
        auto const source{std::string{"(widget-library Example (function Build (params) "
                                      "(SBox :WidthOverride "} +
                          literal + ")))"};
        EXPECT_TRUE(parse_error(source).contains("literal"));
    }
}

struct RenderingCase {
    char const* name;
    std::string_view source;
    std::vector<std::string_view> expected;
};

using SlateRendering = ::testing::TestWithParam<RenderingCase>;

TEST_P(SlateRendering, RendersExpectedText) {
    auto const& test{GetParam()};
    auto document{parse_source(test.source)};
    expect_contains_all(document.render(), test.expected);
}

INSTANTIATE_TEST_SUITE_P(
    SlateDsl,
    SlateRendering,
    ::testing::Values(RenderingCase{"LetBindingsSupportValuesAndMargins",
                                    R"(
(widget-class FOwner
  (function Build
    (params)
    (let ((gap (0 0 0 10))
          (width 512f32))
      (vbox
        (auto :padding gap
          (SBox :WidthOverride width))))))
)",
                                    {"auto const gap{FMargin{0.0f, 0.0f, 0.0f, 10.0f}};",
                                     "auto const width{512.0f};",
                                     "vbox_auto_slot(FMargin{gap})",
                                     ".WidthOverride(width)"}},
                      RenderingCase{"ValueParametersWorkInLetBindingsAndPadding",
                                    R"(
(widget-class FOwner
  (function Build
    (params
      (value padding)
      (value width))
    (let ((box_width width))
      (vbox
        (auto :padding padding
          (SBox :WidthOverride box_width))))))
)",
                                    {"auto const box_width{width};",
                                     "vbox_auto_slot(FMargin{padding})",
                                     ".WidthOverride(box_width)"}},
                      RenderingCase{"RendersSupportedTreeForms",
                                    R"(
(widget-class FOwner
  (function Build
    (params (value title))
    (SSectionPanel
      :Title title
      :Description (loc "Tests" "Description" "Description text")
      :State (method current_state)
      :OnClicked (uobject handle_clicked)
      (slot Header
        (STextBlock :Text title))
      (slot Body
        (assign child_ SBox)))))
)",
                                    {"NSLOCTEXT(\"Tests\", \"Description\", \"Description text\")",
                                     ".State(&self_, &ThisClass::current_state)",
                                     ".OnClicked_UObject(&self_, &ThisClass::handle_clicked)",
                                     ".Header()",
                                     ".Body()",
                                     "SAssignNew(self_.child_, SBox)"}},
                      RenderingCase{"RendersBoxOptionsAndMultipleFunctions",
                                    R"(
(widget-class FOwner
  (function BuildControls
    (params)
    (vbox
      (fill :weight 2 :padding (1 2) :halign right :valign bottom
        (SButton))))
  (function BuildPreview
    (params)
    (SImage)))
)",
                                    {"auto BuildControls()",
                                     "auto BuildPreview()",
                                     "vbox_fill_slot(2.0f, FMargin{1.0f, 2.0f})",
                                     ".HAlign(HAlign_Right)",
                                     ".VAlign(VAlign_Bottom)"}},
                      RenderingCase{"RendersValueParametersAsBoxOptions",
                                    R"(
(widget-class FOwner
  (function Build
    (params
      (value fill_width)
      (value horizontal_alignment)
      (value vertical_alignment))
    (hbox
      (fill :weight fill_width :halign horizontal_alignment :valign vertical_alignment
        (SButton))))
)
)",
                                    {"hbox_fill_slot(fill_width)",
                                     ".HAlign(horizontal_alignment)",
                                     ".VAlign(vertical_alignment)"}}),
    [](auto const& info) { return info.param.name; });

struct InvalidParameterCase {
    char const* name;
    char const* parameters;
    char const* body;
    char const* diagnostic;
};

using SlateInvalidParameter = testing::TestWithParam<InvalidParameterCase>;

TEST_P(SlateInvalidParameter, RejectsInvalidDeclarationOrUse) {
    auto const& test{GetParam()};
    auto const source{std::string{"(widget-class FOwner (function Build "} + test.parameters + " " +
                      test.body + "))"};
    EXPECT_NE(parse_error(source).find(test.diagnostic), std::string::npos) << source;
}

INSTANTIATE_TEST_SUITE_P(
    SlateDsl,
    SlateInvalidParameter,
    testing::Values(
        InvalidParameterCase{"RepeatedCallback",
                             "(params (callback handle))",
                             "(SButton :OnClicked (callback handle) :OnPressed (callback handle))",
                             "callback parameter 'handle' may only be used once"},
        InvalidParameterCase{"RepeatedExisting",
                             "(params (existing child))",
                             "(vbox (auto (existing child)) (auto (existing child)))",
                             "existing parameter 'child' may only be used once"},
        InvalidParameterCase{"UndeclaredCallback",
                             "(params)",
                             "(SButton :OnClicked (callback on_clicked))",
                             "undeclared callback parameter 'on_clicked'"},
        InvalidParameterCase{"IncorrectCallbackRole",
                             "(params (existing on_clicked))",
                             "(SButton :OnClicked (callback on_clicked))",
                             "declared as existing, not callback"},
        InvalidParameterCase{"IncorrectValueRole",
                             "(params (existing label))",
                             "(SButton :Text label)",
                             "declared as existing, not value"},
        InvalidParameterCase{
            "MissingDeclaration", "", "(SButton)", "expected 'params' declaration"},
        InvalidParameterCase{"UnusedExisting",
                             "(params (existing child))",
                             "(SButton)",
                             "unused existing parameter 'child'"},
        InvalidParameterCase{"Duplicate",
                             "(params (existing child) (callback child))",
                             "(SButton)",
                             "duplicate parameter declaration 'child'"}),
    [](auto const& info) { return info.param.name; });

}
}
