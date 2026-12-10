#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/schema_property.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/token_range.h>
#include <lispb/token_kind.h>

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <string_view>

namespace lispb {
namespace {

struct Fixture {
    lispb::Strings strings;
    lispb::Diagnostics diagnostics{strings};
    Sources sources{strings, diagnostics};
    Syntax syntax{strings, sources};

    auto read(std::string_view path, std::string_view source) -> std::span<FormId const> {
        return syntax.forms(read_forms(syntax, sources.add(path, source)));
    }

    auto tokens(std::string_view path, std::string_view source) -> TokenRange {
        return lex(syntax, sources.add(path, source));
    }
};

TEST(Lexer, RecordsTypedLiteralsAndReservedWords) {
    Fixture fixture;
    auto& syntax{fixture.syntax};
    auto const forms{
        fixture.read("tokens", "import texture :output -0xFF 5.f 1.5 true 18446744073709551616")};
    EXPECT_EQ(syntax.keyword(forms[0]), LanguageKeyword::import_names);
    EXPECT_EQ(syntax.kind(forms[1]), TokenKind::symbol);
    EXPECT_EQ(syntax.kind(forms[2]), TokenKind::attribute);
    ASSERT_EQ(syntax.kind(forms[3]), TokenKind::integer);
    EXPECT_EQ(syntax.literal_integer(forms[3]), SignedMagnitude::from_parts(true, 255));
    EXPECT_EQ(syntax.text(forms[3]), "-0xFF");
    ASSERT_EQ(syntax.kind(forms[4]), TokenKind::single);
    EXPECT_EQ(syntax.literal_single(forms[4]), 5.f);
    ASSERT_EQ(syntax.kind(forms[5]), TokenKind::floating);
    EXPECT_EQ(syntax.literal_double(forms[5]), 1.5);
    EXPECT_EQ(syntax.kind(forms[6]), TokenKind::boolean);
    EXPECT_EQ(syntax.kind(forms[7]), TokenKind::invalid_number);
}

TEST(Lexer, RetainsContextualDecimalValuesAlongsideLispIntegers) {
    Fixture fixture;
    auto& syntax{fixture.syntax};
    auto forms{fixture.read("numbers", "010 09 +1e2 -0 0x10 18446744073709551616")};
    EXPECT_EQ(syntax.literal_integer(forms[0]).magnitude, 8u);
    EXPECT_EQ(syntax.decimal_value(forms[0]), 10.);
    EXPECT_TRUE(syntax.spelling(forms[0]).unsigned_digits());
    EXPECT_FALSE(syntax.spelling(forms[0]).decimal_integer());
    EXPECT_EQ(syntax.kind(forms[1]), TokenKind::invalid_number);
    EXPECT_EQ(syntax.decimal_value(forms[1]), 9.);
    EXPECT_TRUE(syntax.spelling(forms[2]).plus_sign());
    EXPECT_TRUE(syntax.spelling(forms[2]).decimal_exponent());
    EXPECT_EQ(syntax.decimal_value(forms[2]), 100.);
    ASSERT_TRUE(syntax.decimal_value(forms[3]));
    EXPECT_TRUE(std::signbit(*syntax.decimal_value(forms[3])));
    EXPECT_FALSE(syntax.decimal_value(forms[4]));
    EXPECT_EQ(syntax.decimal_value(forms[5]), 0x1p64);
}

TEST(SemanticEvaluation, PreservesBooleanAndStringValues) {
    Fixture fixture;
    auto& evaluator{fixture.syntax.evaluator()};
    auto const forms{fixture.read("scalars", R"(false (let ((text "true")) text))")};
    auto const boolean{evaluator.evaluate(forms[0])};
    auto const string{evaluator.evaluate(forms[1])};
    ASSERT_EQ(evaluator.kind(boolean), ValueKind::boolean);
    EXPECT_FALSE(evaluator.boolean(boolean));
    ASSERT_EQ(evaluator.kind(string), ValueKind::string);
    EXPECT_EQ(fixture.strings.view(evaluator.string(string)), "true");
}

TEST(SemanticEvaluation, SinglePrecisionLiteralsRoundAtEachOperation) {
    Fixture fixture;
    auto& evaluator{fixture.syntax.evaluator()};
    auto const forms{
        fixture.read("precision", "5.f 5.0f (+ 16777216.f 1.f 1.f) (+ 16777216.0 1.0 1.0) 0xff")};
    EXPECT_EQ(evaluator.single(evaluator.evaluate(forms[0])), 5.f);
    EXPECT_EQ(evaluator.single(evaluator.evaluate(forms[1])), 5.f);
    EXPECT_EQ(evaluator.single(evaluator.evaluate(forms[2])), 16777216.f);
    EXPECT_EQ(evaluator.floating(evaluator.evaluate(forms[3])), 16777218.0);
    EXPECT_EQ(evaluator.integer(evaluator.evaluate(forms[4])), SignedMagnitude{255});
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
                       "(+ 1.f 1.0)",
                       "3.5e38f",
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
    auto const form{fixture.read("fixture.lispb", "(range :minimum 2 :maximum 5)").front()};
    Parser parser{fixture.syntax};
    Fields fields{parser, form, "range", 0};

    fields.validate({codegen::SchemaProperty::minimum, codegen::SchemaProperty::maximum});
    EXPECT_EQ(parser.integer(fields.required(codegen::SchemaProperty::minimum), "minimum"), 2);
    EXPECT_EQ(fields.optional(codegen::SchemaProperty::maximum), fields.optional("maximum"));
    EXPECT_FALSE(fields.optional(codegen::SchemaProperty::step));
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
    Parser parser{fixture.syntax};
    try {
        Fields fields{parser, form, "range", 0};
        fields.validate({codegen::SchemaProperty::minimum, codegen::SchemaProperty::maximum});
        static_cast<void>(fields.required(codegen::SchemaProperty::minimum));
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
        PropertyDiagnosticCase{"Unknown", "(range :typo 1)", "unknown property ':typo'"},
        PropertyDiagnosticCase{"Disallowed", "(range :header 1)", "unknown property ':header'"},
        PropertyDiagnosticCase{
            "Duplicate", "(range :minimum 1 :minimum 2)", "duplicate property ':minimum'"},
        PropertyDiagnosticCase{
            "Missing", "(range :maximum 2)", "missing required property ':minimum'"},
        PropertyDiagnosticCase{
            "MissingValue", "(range :minimum)", "property ':minimum' requires a value"},
        PropertyDiagnosticCase{"NestedDeclaration",
                               "(range :minimum 1 (child))",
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
    auto const& token{fixture.syntax.token(fixture.syntax.children(forms[0])[1])};
    EXPECT_EQ(fixture.syntax.kind(token), TokenKind::raw_literal);
    EXPECT_EQ(fixture.syntax.tag(token), "cpp");
    EXPECT_EQ(fixture.syntax.text(token),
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
    auto const tokens{fixture.tokens("fixture.lispb", "#cpp{first\nsecond}cpp#\n(next)")};

    ASSERT_GE(tokens.count, 3);
    auto const token{TokenId{tokens.offset + 1}};
    EXPECT_EQ(fixture.syntax.kind(token), TokenKind::left_parenthesis);
    EXPECT_EQ(fixture.sources.location(fixture.syntax.token_span(token)).line, 3);
    EXPECT_EQ(fixture.sources.location(fixture.syntax.token_span(token)).column, 1);
}

TEST(SexprReader, RawLiteralEndsAtFirstExactClosingDelimiter) {
    Fixture fixture;
    auto const tokens{fixture.tokens("fixture.lispb", "#cpp{before}cpp#after")};

    ASSERT_GE(tokens.count, 3);
    auto const raw{TokenId{tokens.offset}};
    auto const atom{TokenId{tokens.offset + 1}};
    EXPECT_EQ(fixture.syntax.kind(raw), TokenKind::raw_literal);
    EXPECT_EQ(fixture.syntax.text(raw), "before");
    EXPECT_EQ(fixture.syntax.token_span(raw).end_offset, 16);
    EXPECT_EQ(fixture.syntax.kind(atom), TokenKind::symbol);
    EXPECT_EQ(fixture.syntax.text(atom), "after");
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
    auto const tokens{fixture.tokens("fixture.lispb", "#c++{value}c++#")};

    ASSERT_GE(tokens.count, 2);
    auto const token{TokenId{tokens.offset}};
    EXPECT_EQ(fixture.syntax.kind(token), TokenKind::symbol);
    EXPECT_EQ(fixture.syntax.text(token), "#c++{value}c++#");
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
