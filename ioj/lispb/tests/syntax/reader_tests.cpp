#include <ioj/expected.h>

#include <lispb/diagnostic_reader.h>
#include <lispb/diagnostics.h>
#include <lispb/evaluator.h>
#include <lispb/fields.h>
#include <lispb/file_bindings.h>
#include <lispb/format_expansion.h>
#include <lispb/forms.h>
#include <lispb/language_keyword.h>
#include <lispb/lexer.h>
#include <lispb/macro_evaluator.h>
#include <lispb/macro_expansions.h>
#include <lispb/reader.h>
#include <lispb/signed_magnitude.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>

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
    Sources sources{strings};
    MacroExpansions expansions;
    Tokens tokens;
    Forms forms;

    auto make_evaluator() -> Evaluator { return Evaluator{diagnostics, tokens, forms, {}}; }

    auto expand(SourceFileId file) -> ErrorOr<FormSpan> {
        using Result = ErrorOr<FormSpan>;
        auto roots{read_forms(diagnostics, sources, tokens, forms, file)};
        RETURN_IF_ERROR(roots);

        FileBindings bindings;
        MacroEvaluator macros{diagnostics, sources, tokens, forms, expansions};
        RETURN_IF_ERROR(macros.expand(std::span{&*roots, 1}, bindings));
        return roots;
    }

    auto read(std::string_view path, std::string_view source) -> ErrorOr<std::span<FormId const>> {
        using Result = ErrorOr<std::span<FormId const>>;
        auto root_form_span{
            read_forms(diagnostics, sources, tokens, forms, sources.add(path, source))};
        if (!root_form_span) {
            return ioj::err<Result>(root_form_span.error());
        }
        return ioj::ok<Result>(forms.ids(*root_form_span));
    }

    auto lex_source(std::string_view path, std::string_view source) -> ErrorOr<TokenSpan> {
        return lex(diagnostics, sources, tokens, sources.add(path, source));
    }
};

TEST(Lexer, RecordsTypedLiteralsAndReservedWords) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    auto const roots{fixture.read("tokens", "import record :header -0xFF 5f32 1.5 true").value()};
    EXPECT_EQ(tokens.keyword(forms.token(roots[0])), LanguageKeyword::ImportNames);
    EXPECT_EQ(tokens.kind(forms.token(roots[1])), TokenKind::Symbol);
    EXPECT_EQ(tokens.keyword(forms.token(roots[1])), LanguageKeyword::Record);
    EXPECT_EQ(tokens.kind(forms.token(roots[2])), TokenKind::Attribute);
    ASSERT_EQ(tokens.kind(forms.token(roots[3])), TokenKind::Integer);
    EXPECT_EQ(tokens.literal_integer(forms.token(roots[3])),
              SignedMagnitude::from_parts(true, 255));
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(roots[3])), "-0xFF");
    EXPECT_EQ(forms.span(tokens, roots[3]).end_offset - forms.span(tokens, roots[3]).offset, 5u);
    ASSERT_EQ(tokens.kind(forms.token(roots[4])), TokenKind::Float32);
    EXPECT_EQ(tokens.literal_float32(forms.token(roots[4])), 5.f);
    ASSERT_EQ(tokens.kind(forms.token(roots[5])), TokenKind::Float64);
    EXPECT_EQ(tokens.literal_float64(forms.token(roots[5])), 1.5);
    EXPECT_EQ(tokens.kind(forms.token(roots[6])), TokenKind::Boolean);
}

TEST(Lexer, ReadsSignedIntegersInEachRadix) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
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
        auto const token{forms.token(fixture.read(test.spelling, test.spelling).value().front())};
        ASSERT_EQ(tokens.kind(token), TokenKind::Integer) << test.spelling;
        EXPECT_EQ(tokens.literal_integer(token), test.value) << test.spelling;
        EXPECT_EQ(tokens.text(fixture.strings, token), test.spelling);
    }
}

TEST(Lexer, ReadsDecimalAndScientificFloat32Literals) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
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
        auto const token{forms.token(fixture.read(test.spelling, test.spelling).value().front())};
        ASSERT_EQ(tokens.kind(token), TokenKind::Float32) << test.spelling;
        auto const value{tokens.literal_float32(token)};
        EXPECT_EQ(value, test.value) << test.spelling;
        EXPECT_EQ(std::signbit(value), std::signbit(test.value)) << test.spelling;
    }
}

TEST(Lexer, ReadsDecimalAndScientificFloat64Literals) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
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
        auto const token{forms.token(fixture.read(test.spelling, test.spelling).value().front())};
        ASSERT_EQ(tokens.kind(token), TokenKind::Float64) << test.spelling;
        auto const value{tokens.literal_float64(token)};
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
        auto const failed{fixture.lex_source("number", source)};
        ASSERT_FALSE(failed);
        {
            auto const span{fixture.diagnostics.span(failed.error())};
            EXPECT_EQ(span.offset, 3u);
            EXPECT_EQ(span.end_offset, source.size());
            EXPECT_TRUE(fixture.diagnostics.message(failed.error()).contains("literal"));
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
        auto const failed{fixture.lex_source("overflow", spelling)};
        ASSERT_FALSE(failed);
        { EXPECT_TRUE(fixture.diagnostics.message(failed.error()).contains("out of range")); }
    }
}

TEST(SemanticEvaluation, PreservesBooleanAndStringValues) {
    Fixture fixture;
    auto evaluator{fixture.make_evaluator()};
    auto const roots{fixture.read("scalars", R"(false "true")").value()};
    auto const boolean{evaluator.evaluate(roots[0]).value()};
    auto const string{evaluator.evaluate(roots[1]).value()};
    ASSERT_EQ(boolean.kind(), ValueKind::Boolean);
    EXPECT_FALSE(evaluator.boolean(boolean));
    ASSERT_EQ(string.kind(), ValueKind::String);
    EXPECT_EQ(fixture.strings.view(evaluator.string(string)), "true");
}

TEST(SemanticEvaluation, FloatLiteralsRoundAtTheirOwnPrecisionAfterEachOperation) {
    Fixture fixture;
    auto evaluator{fixture.make_evaluator()};
    auto const roots{fixture
                         .read("precision",
                               "(+ 16777216f32 1e0f32 1f32) (+ 16777216f64 1e0 1.) "
                               "(+ 010 -0b11 0xff) (- 0f32) (/ -0f64 1e0)")
                         .value()};
    auto const float32_sum{evaluator.evaluate(roots[0]).value()};
    auto const float64_sum{evaluator.evaluate(roots[1]).value()};
    ASSERT_EQ(float32_sum.kind(), ValueKind::Float32);
    ASSERT_EQ(float64_sum.kind(), ValueKind::Float64);
    EXPECT_EQ(evaluator.float32(float32_sum), 16777216.f);
    EXPECT_EQ(evaluator.float64(float64_sum), 16777218.0);
    EXPECT_EQ(evaluator.integer(evaluator.evaluate(roots[2]).value()), SignedMagnitude{262});
    EXPECT_TRUE(std::signbit(evaluator.float32(evaluator.evaluate(roots[3]).value())));
    EXPECT_TRUE(std::signbit(evaluator.float64(evaluator.evaluate(roots[4]).value())));
}

TEST(SemanticEvaluation, FormattedMacroExpansionRoundTripsNumericTypesAndValues) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    auto const file{fixture.sources.add("numeric-macro", R"(
        (defmacro numbers ()
          `(values ,7 ,16777216f32 ,-1e-100f64 ,-0f32 ,-0.0))
        (numbers)
    )")};
    auto const root_form_span{fixture.expand(file).value()};
    auto const original{forms.ids(root_form_span).front()};
    auto const formatted{format_expansion(fixture.strings, tokens, forms, root_form_span)};
    EXPECT_TRUE(formatted.contains("f32"));
    EXPECT_FALSE(formatted.contains("f64"));
    auto const reread{fixture.read("round-trip", formatted).value().front()};
    auto const children{forms.children(reread)};
    ASSERT_EQ(children.size(), 6u);
    for (std::size_t index{1}; index < children.size(); ++index) {
        auto const literal{forms.child(original, index)};
        ASSERT_EQ(tokens.kind(forms.token(children[index])), tokens.kind(forms.token(literal)));
        EXPECT_NE(forms.span(tokens, literal).expansion, ExpansionId{});
        EXPECT_EQ(tokens.scalar_spelling(forms.token(children[index])),
                  tokens.scalar_spelling(forms.token(literal)));
    }
    EXPECT_EQ(tokens.literal_integer(forms.token(children[1])), SignedMagnitude{7});
    EXPECT_EQ(tokens.literal_float32(forms.token(children[2])), 16777216.f);
    EXPECT_EQ(tokens.literal_float64(forms.token(children[3])), -1e-100);
    EXPECT_TRUE(std::signbit(tokens.literal_float32(forms.token(children[4]))));
    EXPECT_TRUE(std::signbit(tokens.literal_float64(forms.token(children[5]))));
}

TEST(SemanticEvaluation, TracksArithmeticResultOrigin) {
    Fixture fixture;
    auto form = fixture.read("nested", "(+ 1 (* 2 3))").value().front();
    auto evaluator{fixture.make_evaluator()};
    auto result = evaluator.evaluate(form).value();
    EXPECT_EQ(evaluator.integer(result), SignedMagnitude{7});
    EXPECT_EQ(evaluator.origin(result), form);
}

TEST(SemanticEvaluation, AcceptsQuoteAndRejectsTemplateForms) {
    Fixture fixture;
    auto evaluator{fixture.make_evaluator()};
    auto const roots{fixture.read("quotation", "'name `(name) (for/list (x '(a b)) x)").value()};
    auto const quoted{evaluator.evaluate(roots.front()).value()};
    ASSERT_EQ(quoted.kind(), ValueKind::Syntax);
    EXPECT_EQ(evaluator.origin(quoted), roots.front());
    EXPECT_EQ(evaluator.quoted(quoted), fixture.forms.child(roots.front(), 1));

    for (auto form : roots.subspan(1)) {
        auto const result{evaluator.evaluate(form)};
        ASSERT_FALSE(result);
        EXPECT_EQ(fixture.diagnostics.kind(result.error()), DiagnosticKind::UnknownEvaluationForm);
    }
}

TEST(SemanticEvaluation, MacroBodiesRejectArithmeticAndOrdinaryDefinitions) {
    struct Case {
        std::string_view source;
        DiagnosticKind expected;
    };
    for (auto test :
         {Case{"(defmacro calc () (+ 1 2)) (calc)", DiagnosticKind::UnknownEvaluationForm},
          Case{"(define item 'name) (defmacro fetch () item) (fetch)",
               DiagnosticKind::UnboundSymbol}}) {
        Fixture fixture;
        auto const result{fixture.expand(fixture.sources.add("macro", test.source))};
        ASSERT_FALSE(result);
        EXPECT_EQ(fixture.diagnostics.kind(result.error()), test.expected);
    }
}

TEST(SemanticEvaluation, DestructuringShadowsAndRestoresMacroParameters) {
    Fixture fixture;
    auto const file{fixture.sources.add("shadow", R"(
        (defmacro rows (name type &rest items)
          `(result ,@(for/list ((name value) items) `(,name ,type ,value)) ,name))
        (rows outer number (first 1) (second 2))
    )")};
    auto const roots{fixture.expand(file).value()};
    EXPECT_EQ(format_expansion(fixture.strings, fixture.tokens, fixture.forms, roots),
              "(result\n  (first number 1)\n  (second number 2)\n  outer)\n");
}

TEST(SemanticEvaluation, TemplateBindingsSpliceSyntax) {
    Fixture fixture;
    auto file{fixture.sources.add("macros", R"(
        (defmacro bind-many (unused &rest items) `(bindings ,@items))
        (bind-many (bind-many) a b)
        (bind-many ignored)
    )")};
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    auto const root_form_span{fixture.expand(file).value()};
    auto roots{forms.ids(root_form_span)};
    ASSERT_EQ(roots.size(), 2u);
    auto first{forms.children(roots[0])};
    auto second{forms.children(roots[1])};
    ASSERT_EQ(first.size(), 3u);
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(first[1])), "a");
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(first[2])), "b");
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
        auto evaluator{fixture.make_evaluator()};
        EXPECT_FALSE(evaluator.evaluate(fixture.read("invalid", input).value().front()));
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
        auto evaluator{fixture.make_evaluator()};
        EXPECT_EQ(
            evaluator.spelling(
                evaluator.evaluate(fixture.read("arithmetic", test.input).value().front()).value()),
            test.result);
    }
}
TEST(SemanticEvaluation, ComputedTypeErrorUsesEntireOperandSpan) {
    Fixture fixture;
    auto form = fixture.read("types", "(+ 1 (/ 8. 2.))").value().front();
    auto evaluator{fixture.make_evaluator()};
    auto const failed{evaluator.evaluate(form)};
    ASSERT_FALSE(failed);
    {
        auto span = fixture.diagnostics.span(failed.error());
        EXPECT_EQ(span.offset, 5u);
        EXPECT_EQ(span.end_offset, 14u);
        ASSERT_EQ(fixture.diagnostics.kind(failed.error()),
                  DiagnosticKind::IncompatibleFloat64Operand);
        DiagnosticReader reader{fixture.diagnostics};
        reader.read<DiagnosticKind::IncompatibleFloat64Operand>(
            [](double operand, LanguageKeyword operation) {
                EXPECT_EQ(operand, 4.0);
                EXPECT_EQ(operation, LanguageKeyword::Add);
            });
        reader.finish();
        EXPECT_TRUE(fixture.diagnostics.message(failed.error()).contains("4.0"));
    }
}

TEST(SexprReader, GeneratedPropertyNamesSupportTypedLookup) {
    Fixture fixture;
    auto const form{
        fixture.read("fixture.lispb", "(integer-scalar :minimum 2 :maximum 5)").value().front()};
    auto fields{Fields::make(fixture.diagnostics,
                             fixture.sources,
                             fixture.tokens,
                             fixture.forms,
                             {form, LanguageKeyword::IntegerScalar},
                             0,
                             is_schema_integer_scalar_properties)
                    .value()};

    auto evaluator{fixture.make_evaluator()};
    auto const minimum{fields.required(fixture.diagnostics, LanguageKeyword::Minimum).value()};
    EXPECT_EQ(evaluator.bounded_integer(minimum, "minimum").value(), 2);
    EXPECT_EQ(fields.optional(lispb::LanguageKeyword::Maximum),
              std::optional{fixture.forms.child(form, 4)});
    EXPECT_FALSE(fields.optional(lispb::LanguageKeyword::BitWidth));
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
    auto const form{fixture.read("fixture.lispb", test.source).value().front()};
    auto check = [&]() -> DiagnosticId {
        auto fields{Fields::make(fixture.diagnostics,
                                 fixture.sources,
                                 fixture.tokens,
                                 fixture.forms,
                                 {form, LanguageKeyword::IntegerScalar},
                                 0,
                                 is_schema_integer_scalar_properties)};
        if (!fields) {
            return fields.error();
        }
        auto minimum{fields->required(fixture.diagnostics, LanguageKeyword::Minimum)};
        if (!minimum) {
            return minimum.error();
        }
        return {};
    };
    auto const id{check()};
    ASSERT_NE(id, DiagnosticId{});
    EXPECT_EQ(fixture.diagnostics.message(id), test.message);
    EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(id)).path, "fixture.lispb");
    if (test.message.starts_with("unknown property")) {
        ASSERT_EQ(fixture.diagnostics.kind(id), DiagnosticKind::UnknownProperty);
        DiagnosticReader reader{fixture.diagnostics};
        reader.read<DiagnosticKind::UnknownProperty>(
            [&](StringId name) { EXPECT_TRUE(test.message.contains(fixture.strings.view(name))); });
        reader.finish();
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
    auto const roots{fixture.read("fixture.scm", "(outer\n  (inner value))").value()};
    ASSERT_EQ(roots.size(), 1);
    EXPECT_EQ(fixture.forms.head(fixture.strings, fixture.tokens, roots[0]), "outer");
    ASSERT_EQ(fixture.forms.children(roots[0]).size(), 2);
    EXPECT_EQ(
        fixture.forms.head(fixture.strings, fixture.tokens, fixture.forms.children(roots[0])[1]),
        "inner");
    auto const location{fixture.sources.location(
        fixture.forms.token_span(fixture.tokens, fixture.forms.children(roots[0])[1]))};
    EXPECT_EQ(location.path, "fixture.scm");
    EXPECT_EQ(location.line, 2);
    EXPECT_EQ(location.column, 3);
    EXPECT_EQ(fixture.sources.location(fixture.forms.closing_span(fixture.tokens, roots[0])).column,
              16);
    EXPECT_EQ(fixture.forms.span(fixture.tokens, roots[0]).end_offset, 23);
}

TEST(SexprReader, ReadsEscapedStrings) {
    Fixture fixture;
    auto const roots{fixture.read("fixture.scm", R"((value "line\n\"quoted\""))").value()};
    ASSERT_EQ(roots.size(), 1);
    ASSERT_EQ(fixture.forms.children(roots[0]).size(), 2);
    auto const child{fixture.forms.child(roots[0], 1)};
    auto const token{fixture.forms.token(child)};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::String);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, token), "line\n\"quoted\"");
    EXPECT_EQ(fixture.forms.span(fixture.tokens, child).end_offset, 25);
}

TEST(SexprReader, ReadsOpaqueTaggedRawLiterals) {
    Fixture fixture;
    auto const source{R"lisp((value #cpp{if (ready) {
    auto const path = "C:\\generated\\file";
    // Braces in comments are opaque: { }
    use(path);
}}cpp#))lisp"};
    auto const roots{fixture.read("fixture.lispb", source).value()};

    ASSERT_EQ(roots.size(), 1);
    ASSERT_EQ(fixture.forms.children(roots[0]).size(), 2);
    auto const token{fixture.forms.token(fixture.forms.children(roots[0])[1])};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::RawLiteral);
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
    auto const roots{fixture.read("fixture.lispb", "#hlsl{\r\n  return Value;\r\n}hlsl#").value()};

    ASSERT_EQ(roots.size(), 1);
    EXPECT_EQ(fixture.tokens.kind(fixture.forms.token(roots[0])), TokenKind::RawLiteral);
    EXPECT_EQ(fixture.tokens.tag(fixture.strings, fixture.forms.token(roots[0])), "hlsl");
    EXPECT_EQ(fixture.tokens.text(fixture.strings, fixture.forms.token(roots[0])),
              "\r\n  return Value;\r\n");

    auto const empty{fixture.read("fixture.lispb", "#cpp{}cpp#").value()};
    ASSERT_EQ(empty.size(), 1);
    EXPECT_TRUE(fixture.tokens.text(fixture.strings, fixture.forms.token(empty[0])).empty());
}

TEST(SexprReader, PreservesSourcePositionAfterRawLiteral) {
    Fixture fixture;
    auto const token_span{
        fixture.lex_source("fixture.lispb", "#cpp{first\nsecond}cpp#\n(next)").value()};

    ASSERT_GE(token_span.count, 3);
    auto const token{TokenId{token_span.offset + 1}};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::LeftParenthesis);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).line, 3);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).column, 1);
}

TEST(SexprReader, RawLiteralEndsAtFirstExactClosingDelimiter) {
    Fixture fixture;
    auto const token_span{fixture.lex_source("fixture.lispb", "#cpp{before}cpp#after").value()};

    ASSERT_GE(token_span.count, 3);
    auto const raw{TokenId{token_span.offset}};
    auto const atom{TokenId{token_span.offset + 1}};
    EXPECT_EQ(fixture.tokens.kind(raw), TokenKind::RawLiteral);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, raw), "before");
    EXPECT_EQ(fixture.tokens.span(raw).end_offset, 16);
    EXPECT_EQ(fixture.tokens.kind(atom), TokenKind::Symbol);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, atom), "after");
}

TEST(SexprReader, RejectsUnterminatedRawLiteralAtOpeningSpan) {
    Fixture fixture;
    auto const failed{fixture.read("fixture.lispb", "\n  #cpp{unterminated")};
    ASSERT_FALSE(failed);
    {
        EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(failed.error())).line, 2);
        EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(failed.error())).column, 3);
        EXPECT_TRUE(fixture.diagnostics.message(failed.error()).contains("expected '}cpp#'"));
    }
}

TEST(SexprReader, DoesNotRecognizeCPlusPlusAsARawTag) {
    Fixture fixture;
    auto const token_span{fixture.lex_source("fixture.lispb", "#c++{value}c++#").value()};

    ASSERT_GE(token_span.count, 2);
    auto const token{TokenId{token_span.offset}};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::Symbol);
    EXPECT_EQ(fixture.tokens.text(fixture.strings, token), "#c++{value}c++#");
}

struct InvalidParenthesisCase {
    char const* name;
    std::string_view source;
};

using SexprParenthesis = ::testing::TestWithParam<InvalidParenthesisCase>;

TEST_P(SexprParenthesis, RejectsInvalidClosingParenthesis) {
    Fixture fixture;
    EXPECT_FALSE(fixture.read("fixture.scm", GetParam().source));
}

INSTANTIATE_TEST_SUITE_P(InvalidForms,
                         SexprParenthesis,
                         ::testing::Values(InvalidParenthesisCase{"Missing", "(outer (inner)"},
                                           InvalidParenthesisCase{"Unexpected", ")"}),
                         [](auto const& info) { return info.param.name; });

}
}
