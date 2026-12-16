#include <lispb/diagnostics.h>
#include <lispb/format_expansion.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/token_range.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace lispb {
namespace {

struct Fixture {
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    Sources sources{strings, diagnostics};
    Tokens tokens;
    Syntax syntax{sources, tokens};

    auto read(std::string_view path, std::string_view source) -> std::span<FormId const> {
        return syntax.forms(read_forms(syntax, sources.add(path, source)));
    }

    auto lex_source(std::string_view path, std::string_view source) -> TokenRange {
        return lex(sources, tokens, sources.add(path, source));
    }
};

TEST(Lexer, RecordsTypedLiteralsAndReservedWords) {
    Fixture fixture;
    auto& syntax{fixture.syntax};
    auto const forms{fixture.read("tokens", "import record :header -0xFF 5f32 1.5 true")};
    EXPECT_EQ(syntax.keyword(forms[0]), LanguageKeyword::import_names);
    EXPECT_EQ(syntax.kind(forms[1]), TokenKind::symbol);
    EXPECT_EQ(syntax.keyword(forms[1]), LanguageKeyword::record);
    EXPECT_EQ(syntax.kind(forms[2]), TokenKind::attribute);
    ASSERT_EQ(syntax.kind(forms[3]), TokenKind::integer);
    EXPECT_EQ(syntax.literal_integer(forms[3]), SignedMagnitude::from_parts(true, 255));
    EXPECT_EQ(syntax.text(forms[3]), "-0xFF");
    EXPECT_EQ(syntax.span(forms[3]).end_offset - syntax.span(forms[3]).offset, 5u);
    ASSERT_EQ(syntax.kind(forms[4]), TokenKind::float32);
    EXPECT_EQ(syntax.literal_float32(forms[4]), 5.f);
    ASSERT_EQ(syntax.kind(forms[5]), TokenKind::float64);
    EXPECT_EQ(syntax.literal_float64(forms[5]), 1.5);
    EXPECT_EQ(syntax.kind(forms[6]), TokenKind::boolean);
}

TEST(Lexer, ReadsSignedIntegersInEachRadix) {
    Fixture fixture;
    auto const& syntax{fixture.syntax};
    auto const maximum{std::numeric_limits<std::uint64_t>::max()};
    struct Case {
        std::string_view spelling;
        SignedMagnitude value;
    };
    for (auto const& test :
         {Case{"010", 10},
          Case{"09", 9},
          Case{"-010", -10},
          Case{"+00", 0},
          Case{"-0", 0},
          Case{"0xFF", 255},
          Case{"+0XfF", 255},
          Case{"0x1e3", 483},
          Case{"0x1f32", 7986},
          Case{"0b1010", 10},
          Case{"-0B1010", -10},
          Case{"18446744073709551615", maximum},
          Case{"-0xFFFFFFFFFFFFFFFF", SignedMagnitude::from_parts(true, maximum)}}) {
        auto const form{fixture.read(test.spelling, test.spelling).front()};
        ASSERT_EQ(syntax.kind(form), TokenKind::integer) << test.spelling;
        EXPECT_EQ(syntax.literal_integer(form), test.value) << test.spelling;
        EXPECT_EQ(syntax.text(form), test.spelling);
    }
}

TEST(Lexer, ReadsDecimalAndScientificFloat32Literals) {
    Fixture fixture;
    auto const& syntax{fixture.syntax};
    struct Case {
        std::string_view spelling;
        float value;
    };
    for (auto const& test : {Case{"5f32", 5.f},
                             Case{"5.5f32", 5.5f},
                             Case{"-.5f32", -0.5f},
                             Case{"+5.f32", 5.f},
                             Case{"1e3f32", 1000.f},
                             Case{"-2E-1f32", -0.2f},
                             Case{"+2.5e+2f32", 250.f},
                             Case{"16777217f32", 16777216.f},
                             Case{"1e-45f32", std::numeric_limits<float>::denorm_min()},
                             Case{"-0f32", -0.f}}) {
        auto const form{fixture.read(test.spelling, test.spelling).front()};
        ASSERT_EQ(syntax.kind(form), TokenKind::float32) << test.spelling;
        auto const value{syntax.literal_float32(form)};
        EXPECT_EQ(value, test.value) << test.spelling;
        EXPECT_EQ(std::signbit(value), std::signbit(test.value)) << test.spelling;
    }
}

TEST(Lexer, ReadsDecimalAndScientificFloat64Literals) {
    Fixture fixture;
    auto const& syntax{fixture.syntax};
    struct Case {
        std::string_view spelling;
        double value;
    };
    for (auto const& test : {Case{"5f64", 5.},
                             Case{"5.0", 5.},
                             Case{"5.", 5.},
                             Case{"-.5", -0.5},
                             Case{"+5.f64", 5.},
                             Case{"1e3", 1000.},
                             Case{"-2E-1f64", -0.2},
                             Case{"+2.5e+2", 250.},
                             Case{"16777217f64", 16777217.},
                             Case{"5e-324f64", std::numeric_limits<double>::denorm_min()},
                             Case{"-0e0", -0.},
                             Case{"-0f64", -0.}}) {
        auto const form{fixture.read(test.spelling, test.spelling).front()};
        ASSERT_EQ(syntax.kind(form), TokenKind::float64) << test.spelling;
        auto const value{syntax.literal_float64(form)};
        EXPECT_EQ(value, test.value) << test.spelling;
        EXPECT_EQ(std::signbit(value), std::signbit(test.value)) << test.spelling;
    }
}

TEST(Lexer, RejectsMalformedNumericLiteralsAtTheirSpans) {
    for (auto const spelling :
         {"0o10",   "0O10",  "5.0f",  "5f",    "1e3f", "5F32",   "5f16",   "5f32f64",
          "0x",     "0xG",   "0x1.5", "0x1p4", "0b",   "0b102",  "0b1f32", "1e",
          "1e+f32", "1e--2", "1e2.0", "1..0",  ".f64", "--2f32", "+-3",    "1_000"}) {
        SCOPED_TRACE(spelling);
        Fixture fixture;
        auto const source{std::string{"\n  "} + spelling};
        try {
            static_cast<void>(fixture.lex_source("number", source));
            FAIL() << "Expected invalid literal";
        } catch (SourceError const& error) {
            auto const span{fixture.diagnostics.span(error.diagnostic())};
            EXPECT_EQ(span.offset, 3u);
            EXPECT_EQ(span.end_offset, source.size());
            EXPECT_TRUE(fixture.diagnostics.message(error.diagnostic()).contains("literal"));
        }
    }
}

TEST(Lexer, RejectsOutOfRangeNumericLiterals) {
    for (auto const spelling :
         {"18446744073709551616",
          "-18446744073709551616",
          "0x10000000000000000",
          "0b10000000000000000000000000000000000000000000000000000000000000000",
          "3.5e38f32",
          "1e-100f32",
          "1e309",
          "1e309f64",
          "-1e-400f64"}) {
        SCOPED_TRACE(spelling);
        Fixture fixture;
        try {
            static_cast<void>(fixture.lex_source("overflow", spelling));
            FAIL() << "Expected range error";
        } catch (SourceError const& error) {
            EXPECT_TRUE(fixture.diagnostics.message(error.diagnostic()).contains("out of range"));
        }
    }
}

TEST(SemanticEvaluation, PreservesBooleanAndStringValues) {
    Fixture fixture;
    auto& evaluator{fixture.syntax.evaluator()};
    auto const forms{fixture.read("scalars", R"(false (let ((text "true")) text))")};
    auto const boolean{evaluator.evaluate(forms[0])};
    auto const string{evaluator.evaluate(forms[1])};
    ASSERT_EQ(boolean.kind(), ValueKind::boolean);
    EXPECT_FALSE(evaluator.boolean(boolean));
    ASSERT_EQ(string.kind(), ValueKind::string);
    EXPECT_EQ(fixture.strings.view(evaluator.string(string)), "true");
}

TEST(SemanticEvaluation, FloatLiteralsRoundAtTheirOwnPrecisionAfterEachOperation) {
    Fixture fixture;
    auto& evaluator{fixture.syntax.evaluator()};
    auto const forms{fixture.read("precision",
                                  "(+ 16777216f32 1e0f32 1f32) (+ 16777216f64 1e0 1.) "
                                  "(+ 010 -0b11 0xff) (- 0f32) (/ -0f64 1e0)")};
    auto const float32_sum{evaluator.evaluate(forms[0])};
    auto const float64_sum{evaluator.evaluate(forms[1])};
    ASSERT_EQ(float32_sum.kind(), ValueKind::float32);
    ASSERT_EQ(float64_sum.kind(), ValueKind::float64);
    EXPECT_EQ(evaluator.float32(float32_sum), 16777216.f);
    EXPECT_EQ(evaluator.float64(float64_sum), 16777218.0);
    EXPECT_EQ(evaluator.integer(evaluator.evaluate(forms[2])), SignedMagnitude{262});
    EXPECT_TRUE(std::signbit(evaluator.float32(evaluator.evaluate(forms[3]))));
    EXPECT_TRUE(std::signbit(evaluator.float64(evaluator.evaluate(forms[4]))));
}

TEST(SemanticEvaluation, FormattedMacroExpansionRoundTripsNumericTypesAndValues) {
    Fixture fixture;
    auto& syntax{fixture.syntax};
    auto const file{fixture.sources.add("numeric-macro", R"(
        (defmacro numbers ()
          `(values ,(+ 010 -0b11) ,(+ 16777216f32 1f32) ,(- 1e-100f64) ,(- 0f32) ,(- 0.0)))
        (numbers)
    )")};
    auto const expansion{expand_source(syntax, file)};
    auto const original{syntax.forms(expansion).front()};
    auto const formatted{format_expansion(syntax, expansion)};
    EXPECT_TRUE(formatted.contains("f32"));
    EXPECT_FALSE(formatted.contains("f64"));
    auto const reread{fixture.read("round-trip", formatted).front()};
    auto const children{syntax.children(reread)};
    ASSERT_EQ(children.size(), 6u);
    for (std::size_t index{1}; index < children.size(); ++index) {
        auto const literal{syntax.child(original, index)};
        ASSERT_EQ(syntax.kind(children[index]), syntax.kind(literal));
        EXPECT_NE(syntax.span(literal).expansion.value, 0u);
        EXPECT_EQ(syntax.scalar_spelling(children[index]), syntax.scalar_spelling(literal));
    }
    EXPECT_EQ(syntax.literal_integer(children[1]), SignedMagnitude{7});
    EXPECT_EQ(syntax.literal_float32(children[2]), 16777216.f);
    EXPECT_EQ(syntax.literal_float64(children[3]), -1e-100);
    EXPECT_TRUE(std::signbit(syntax.literal_float32(children[4])));
    EXPECT_TRUE(std::signbit(syntax.literal_float64(children[5])));
}

TEST(SemanticEvaluation, RejectsNumericBindingNames) {
    Fixture fixture;
    auto& evaluator{fixture.syntax.evaluator()};
    auto const form{fixture.read("bad-binding", "(let ((010 2)) 010)").front()};
    EXPECT_THROW(evaluator.evaluate(form), SourceError);
}
TEST(SemanticEvaluation, TracksComputedAndExpandedValues) {
    Fixture fixture;
    auto form = fixture.read("nested", "(+ 1 (* 2 3))").front();
    Evaluator evaluator{fixture.syntax};
    auto result = evaluator.evaluate(form);
    EXPECT_EQ(evaluator.integer(result), SignedMagnitude{7});
    EXPECT_EQ(evaluator.origin(result), form);
    auto templ = fixture.read("template", "`(/ input ,(* 2 4))").front();
    auto expanded = evaluator.quoted(evaluator.evaluate(templ));
    auto const literal{fixture.syntax.child(expanded, 2)};
    ASSERT_EQ(fixture.syntax.kind(literal), TokenKind::integer);
    EXPECT_EQ(fixture.syntax.literal_integer(literal), SignedMagnitude{8});
    EXPECT_EQ(evaluator.integer(evaluator.evaluate(literal)), SignedMagnitude{8});
    EXPECT_EQ(fixture.syntax.head(fixture.syntax.child(fixture.syntax.child(templ, 1), 2)),
              "unquote");
}
TEST(SemanticEvaluation, TemplateBindingsSpliceSyntaxAndGenerateFreshNames) {
    Fixture fixture;
    auto file{fixture.sources.add("macros", R"(
        (defmacro bind-many (unused &rest items)
          (let ((temp (gensym))) `(bindings ,temp ,@items ,temp)))
        (bind-many (bind-many) a b)
        (bind-many ignored)
    )")};
    auto& syntax{fixture.syntax};
    auto roots{syntax.forms(expand_forms(syntax, read_forms(syntax, file)))};
    ASSERT_EQ(roots.size(), 2u);
    auto first{syntax.children(roots[0])};
    auto second{syntax.children(roots[1])};
    ASSERT_EQ(first.size(), 5u);
    ASSERT_EQ(second.size(), 3u);
    EXPECT_EQ(syntax.identifier(first[1]), syntax.identifier(first[4]));
    EXPECT_NE(syntax.identifier(first[1]), syntax.identifier(second[1]));
    EXPECT_EQ(syntax.text(first[2]), "a");
    EXPECT_EQ(syntax.text(first[3]), "b");
}
TEST(SemanticEvaluation, RejectsInvalidArithmetic) {
    for (auto input : {"(+ 4. 1)",
                       "(/ 1)",
                       "(/ 2 0)",
                       "(+ 1f32 1e0)",
                       "(* 3e38f32 2f32)",
                       "(* 1e308f64 2.)",
                       "(/ 1f32 -0f32)",
                       "(* 18446744073709551615 2)",
                       ",4",
                       "(+ 1 'x)"}) {
        Fixture fixture;
        Evaluator evaluator{fixture.syntax};
        EXPECT_THROW(evaluator.evaluate(fixture.read("invalid", input).front()), SourceError);
    }
}

TEST(SemanticEvaluation, FoldsHomogeneousOperandsLeftToRight) {
    struct Case {
        std::string_view input;
        std::string_view result;
    };
    for (auto test : {Case{"(+)", "0"},
                      Case{"(*)", "1"},
                      Case{"(+ 1 2)", "3"},
                      Case{"(- 10 5)", "5"},
                      Case{"(* 4 8)", "32"},
                      Case{"(/ 100 2)", "50"},
                      Case{"(/ -11 2 2)", "-2"},
                      Case{"(- 8)", "-8"},
                      Case{"(- 8 3 2)", "3"},
                      Case{"(/ 4. 2.0)", "2.0"},
                      Case{"(* -18446744073709551615 -1)", "18446744073709551615"}}) {
        Fixture fixture;
        auto& evaluator = fixture.syntax.evaluator();
        EXPECT_EQ(
            evaluator.spelling(evaluator.evaluate(fixture.read("arithmetic", test.input).front())),
            test.result);
    }
}
TEST(SemanticEvaluation, NestedQuasiquotePreservesInnerUnquote) {
    Fixture fixture;
    auto form = fixture.read("nested", "`(a `(b ,(+ 1 2)) ,(quote c))").front();
    auto& evaluator = fixture.syntax.evaluator();
    auto outer = evaluator.quoted(evaluator.evaluate(form));
    EXPECT_EQ(fixture.syntax.text(fixture.syntax.child(outer, 2)), "c");
    auto inner = fixture.syntax.child(fixture.syntax.child(outer, 1), 1);
    EXPECT_EQ(fixture.syntax.head(fixture.syntax.child(inner, 1)), "unquote");
}
TEST(SemanticEvaluation, ComputedTypeErrorUsesEntireOperandSpan) {
    Fixture fixture;
    auto form = fixture.read("types", "(+ 1 (/ 8. 2.))").front();
    try {
        fixture.syntax.evaluator().evaluate(form);
        FAIL() << "expected a type error";
    } catch (SourceError const& e) {
        auto span = fixture.diagnostics.span(e.diagnostic());
        EXPECT_EQ(span.offset, 5u);
        EXPECT_EQ(span.end_offset, 14u);
        EXPECT_TRUE(fixture.diagnostics.message(e.diagnostic()).contains("4.0"));
    }
}

TEST(SexprReader, GeneratedPropertyNamesSupportTypedLookup) {
    Fixture fixture;
    auto const form{
        fixture.read("fixture.lispb", "(integer-scalar :minimum 2 :maximum 5)").front()};
    Fields fields{fixture.syntax, form, LanguageKeyword::integer_scalar, 0};

    fields.validate(is_schema_integer_scalar_properties);
    EXPECT_EQ(fixture.syntax.evaluator().bounded_integer(
                  fields.required(lispb::LanguageKeyword::minimum), "minimum"),
              2);
    EXPECT_EQ(fields.optional(lispb::LanguageKeyword::maximum),
              std::optional{fixture.syntax.child(form, 4)});
    EXPECT_FALSE(fields.optional(lispb::LanguageKeyword::step));
}

struct PropertyDiagnosticCase {
    char const* name;
    std::string_view source;
    std::string_view message;
};

using SexprPropertyDiagnostic = ::testing::TestWithParam<PropertyDiagnosticCase>;

TEST_P(SexprPropertyDiagnostic, PreservesDiagnosticTextAndPath) {
    auto const& test{GetParam()};
    SCOPED_TRACE(test.source);
    Fixture fixture;
    auto const form{fixture.read("fixture.lispb", test.source).front()};
    try {
        Fields fields{fixture.syntax, form, LanguageKeyword::integer_scalar, 0};
        fields.validate(is_schema_integer_scalar_properties);
        static_cast<void>(fields.required(lispb::LanguageKeyword::minimum));
        FAIL() << "Expected source error";
    } catch (SourceError const& error) {
        EXPECT_EQ(fixture.diagnostics.message(error.diagnostic()), test.message);
        EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(error.diagnostic())).path,
                  "fixture.lispb");
    }
}

INSTANTIATE_TEST_SUITE_P(
    InvalidProperties,
    SexprPropertyDiagnostic,
    ::testing::Values(
        PropertyDiagnosticCase{"Unknown", "(integer-scalar :typo 1)", "unknown property ':typo'"},
        PropertyDiagnosticCase{
            "Disallowed", "(integer-scalar :header 1)", "unknown property ':header'"},
        PropertyDiagnosticCase{
            "Duplicate", "(integer-scalar :minimum 1 :minimum 2)", "duplicate property ':minimum'"},
        PropertyDiagnosticCase{
            "Missing", "(integer-scalar :maximum 2)", "missing required property ':minimum'"},
        PropertyDiagnosticCase{
            "MissingValue", "(integer-scalar :minimum)", "property ':minimum' requires a value"},
        PropertyDiagnosticCase{"NestedDeclaration",
                               "(integer-scalar :minimum 1 (child))",
                               "unexpected nested declaration 'child'"}),
    [](auto const& info) { return info.param.name; });

TEST(SexprReader, ReadsNestedFormsAndPreservesSpans) {
    Fixture fixture;
    auto const forms{fixture.read("fixture.scm", "(outer\n  (inner value))")};
    ASSERT_EQ(forms.size(), 1);
    EXPECT_EQ(fixture.syntax.head(forms[0]), "outer");
    ASSERT_EQ(fixture.syntax.children(forms[0]).size(), 2);
    EXPECT_EQ(fixture.syntax.head(fixture.syntax.children(forms[0])[1]), "inner");
    auto const location{
        fixture.sources.location(fixture.syntax.token_span(fixture.syntax.children(forms[0])[1]))};
    EXPECT_EQ(location.path, "fixture.scm");
    EXPECT_EQ(location.line, 2);
    EXPECT_EQ(location.column, 3);
    EXPECT_EQ(fixture.sources.location(fixture.syntax.closing_span(forms[0])).column, 16);
    EXPECT_EQ(fixture.syntax.span(forms[0]).end_offset, 23);
}

TEST(SexprReader, ReadsEscapedStrings) {
    Fixture fixture;
    auto const forms{fixture.read("fixture.scm", R"((value "line\n\"quoted\""))")};
    ASSERT_EQ(forms.size(), 1);
    ASSERT_EQ(fixture.syntax.children(forms[0]).size(), 2);
    EXPECT_EQ(fixture.syntax.kind(fixture.syntax.children(forms[0])[1]), TokenKind::string);
    EXPECT_EQ(fixture.syntax.text(fixture.syntax.children(forms[0])[1]), "line\n\"quoted\"");
    EXPECT_EQ(fixture.syntax.span(fixture.syntax.children(forms[0])[1]).end_offset, 25);
}

TEST(SexprReader, ReadsOpaqueTaggedRawLiterals) {
    Fixture fixture;
    auto const source{R"lisp((value #cpp{if (ready) {
    auto const path = "C:\\generated\\file";
    // Braces in comments are opaque: { }
    use(path);
}}cpp#))lisp"};
    auto const forms{fixture.read("fixture.lispb", source)};

    ASSERT_EQ(forms.size(), 1);
    ASSERT_EQ(fixture.syntax.children(forms[0]).size(), 2);
    auto const token{fixture.syntax.token(fixture.syntax.children(forms[0])[1])};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::raw_literal);
    EXPECT_EQ(fixture.tokens.tag(fixture.strings, token), "cpp");
    EXPECT_EQ(fixture.tokens.text(fixture.strings, token),
              "if (ready) {\n"
              "    auto const path = \"C:\\\\generated\\\\file\";\n"
              "    // Braces in comments are opaque: { }\n"
              "    use(path);\n"
              "}");
}

TEST(SexprReader, PreservesRawLiteralWhitespaceAndSupportsGenericTags) {
    Fixture fixture;
    auto const forms{fixture.read("fixture.lispb", "#hlsl{\r\n  return Value;\r\n}hlsl#")};

    ASSERT_EQ(forms.size(), 1);
    EXPECT_EQ(fixture.syntax.kind(forms[0]), TokenKind::raw_literal);
    EXPECT_EQ(fixture.syntax.tag(forms[0]), "hlsl");
    EXPECT_EQ(fixture.syntax.text(forms[0]), "\r\n  return Value;\r\n");

    auto const empty{fixture.read("fixture.lispb", "#cpp{}cpp#")};
    ASSERT_EQ(empty.size(), 1);
    EXPECT_TRUE(fixture.syntax.text(empty[0]).empty());
}

TEST(SexprReader, PreservesSourcePositionAfterRawLiteral) {
    Fixture fixture;
    auto const range{fixture.lex_source("fixture.lispb", "#cpp{first\nsecond}cpp#\n(next)")};

    ASSERT_GE(range.count, 3);
    auto const token{TokenId{range.offset + 1}};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::left_parenthesis);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).line, 3);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).column, 1);
}

TEST(SexprReader, RawLiteralEndsAtFirstExactClosingDelimiter) {
    Fixture fixture;
    auto const range{fixture.lex_source("fixture.lispb", "#cpp{before}cpp#after")};

    ASSERT_GE(range.count, 3);
    auto const raw{TokenId{range.offset}};
    auto const atom{TokenId{range.offset + 1}};
    EXPECT_EQ(fixture.tokens.kind(raw), TokenKind::raw_literal);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, raw), "before");
    EXPECT_EQ(fixture.tokens.span(raw).end_offset, 16);
    EXPECT_EQ(fixture.tokens.kind(atom), TokenKind::symbol);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, atom), "after");
}

TEST(SexprReader, RejectsUnterminatedRawLiteralAtOpeningSpan) {
    Fixture fixture;
    try {
        static_cast<void>(fixture.read("fixture.lispb", "\n  #cpp{unterminated"));
        FAIL() << "Expected source error";
    } catch (SourceError const& error) {
        EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(error.diagnostic())).line, 2);
        EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(error.diagnostic())).column, 3);
        EXPECT_TRUE(std::string{error.what()}.contains("expected '}cpp#'"));
    }
}

TEST(SexprReader, DoesNotRecognizeCPlusPlusAsARawTag) {
    Fixture fixture;
    auto const range{fixture.lex_source("fixture.lispb", "#c++{value}c++#")};

    ASSERT_GE(range.count, 2);
    auto const token{TokenId{range.offset}};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::symbol);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, token), "#c++{value}c++#");
}

struct InvalidParenthesisCase {
    char const* name;
    std::string_view source;
};

using SexprParenthesis = ::testing::TestWithParam<InvalidParenthesisCase>;

TEST_P(SexprParenthesis, RejectsInvalidClosingParenthesis) {
    Fixture fixture;
    EXPECT_THROW(static_cast<void>(fixture.read("fixture.scm", GetParam().source)), SourceError);
}

INSTANTIATE_TEST_SUITE_P(InvalidForms,
                         SexprParenthesis,
                         ::testing::Values(InvalidParenthesisCase{"Missing", "(outer (inner)"},
                                           InvalidParenthesisCase{"Unexpected", ")"}),
                         [](auto const& info) { return info.param.name; });

}
}
