#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/format_expansion.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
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
    Sources sources{strings};
    Tokens tokens;
    Forms forms;

    auto read(std::string_view path, std::string_view source) -> ErrorOr<std::span<FormId const>> {
        using Result = ErrorOr<std::span<FormId const>>;
        auto roots{read_forms(diagnostics, sources, tokens, forms, sources.add(path, source))};
        if (!roots) {
            return ioj::err<Result>(roots.error());
        }
        return ioj::ok<Result>(forms.items(*roots));
    }

    auto lex_source(std::string_view path, std::string_view source) -> ErrorOr<TokenRange> {
        return lex(diagnostics, sources, tokens, sources.add(path, source));
    }
};

TEST(Lexer, RecordsTypedLiteralsAndReservedWords) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    auto const roots{fixture.read("tokens", "import record :header -0xFF 5f32 1.5 true").value()};
    EXPECT_EQ(tokens.keyword(forms.token(roots[0])), LanguageKeyword::import_names);
    EXPECT_EQ(tokens.kind(forms.token(roots[1])), TokenKind::symbol);
    EXPECT_EQ(tokens.keyword(forms.token(roots[1])), LanguageKeyword::record);
    EXPECT_EQ(tokens.kind(forms.token(roots[2])), TokenKind::attribute);
    ASSERT_EQ(tokens.kind(forms.token(roots[3])), TokenKind::integer);
    EXPECT_EQ(tokens.literal_integer(forms.token(roots[3])),
              SignedMagnitude::from_parts(true, 255));
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(roots[3])), "-0xFF");
    EXPECT_EQ(forms.span(tokens, roots[3]).end_offset - forms.span(tokens, roots[3]).offset, 5u);
    ASSERT_EQ(tokens.kind(forms.token(roots[4])), TokenKind::float32);
    EXPECT_EQ(tokens.literal_float32(forms.token(roots[4])), 5.f);
    ASSERT_EQ(tokens.kind(forms.token(roots[5])), TokenKind::float64);
    EXPECT_EQ(tokens.literal_float64(forms.token(roots[5])), 1.5);
    EXPECT_EQ(tokens.kind(forms.token(roots[6])), TokenKind::boolean);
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
        ASSERT_EQ(tokens.kind(token), TokenKind::integer) << test.spelling;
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
        ASSERT_EQ(tokens.kind(token), TokenKind::float32) << test.spelling;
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
        ASSERT_EQ(tokens.kind(token), TokenKind::float64) << test.spelling;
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
    Evaluator evaluator;
    auto const roots{fixture.read("scalars", R"(false (let ((text "true")) text))").value()};
    auto const boolean{
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[0])
            .value()};
    auto const string{
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[1])
            .value()};
    ASSERT_EQ(boolean.kind(), ValueKind::boolean);
    EXPECT_FALSE(evaluator.boolean(boolean));
    ASSERT_EQ(string.kind(), ValueKind::string);
    EXPECT_EQ(fixture.strings.view(evaluator.string(string)), "true");
}

TEST(SemanticEvaluation, FloatLiteralsRoundAtTheirOwnPrecisionAfterEachOperation) {
    Fixture fixture;
    Evaluator evaluator;
    auto const roots{fixture
                         .read("precision",
                               "(+ 16777216f32 1e0f32 1f32) (+ 16777216f64 1e0 1.) "
                               "(+ 010 -0b11 0xff) (- 0f32) (/ -0f64 1e0)")
                         .value()};
    auto const float32_sum{
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[0])
            .value()};
    auto const float64_sum{
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[1])
            .value()};
    ASSERT_EQ(float32_sum.kind(), ValueKind::float32);
    ASSERT_EQ(float64_sum.kind(), ValueKind::float64);
    EXPECT_EQ(evaluator.float32(float32_sum), 16777216.f);
    EXPECT_EQ(evaluator.float64(float64_sum), 16777218.0);
    EXPECT_EQ(
        evaluator.integer(
            evaluator
                .evaluate(
                    fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[2])
                .value()),
        SignedMagnitude{262});
    EXPECT_TRUE(std::signbit(evaluator.float32(
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[3])
            .value())));
    EXPECT_TRUE(std::signbit(evaluator.float64(
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, roots[4])
            .value())));
}

TEST(SemanticEvaluation, FormattedMacroExpansionRoundTripsNumericTypesAndValues) {
    Fixture fixture;
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    auto const file{fixture.sources.add("numeric-macro", R"(
        (defmacro numbers ()
          `(values ,(+ 010 -0b11) ,(+ 16777216f32 1f32) ,(- 1e-100f64) ,(- 0f32) ,(- 0.0)))
        (numbers)
    )")};
    Evaluator evaluator;
    auto const expansion{
        expand_source(
            fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, evaluator, file)
            .value()};
    auto const original{forms.items(expansion).front()};
    auto const formatted{format_expansion(fixture.strings, tokens, forms, expansion)};
    EXPECT_TRUE(formatted.contains("f32"));
    EXPECT_FALSE(formatted.contains("f64"));
    auto const reread{fixture.read("round-trip", formatted).value().front()};
    auto const children{forms.children(reread)};
    ASSERT_EQ(children.size(), 6u);
    for (std::size_t index{1}; index < children.size(); ++index) {
        auto const literal{forms.child(original, index)};
        ASSERT_EQ(tokens.kind(forms.token(children[index])), tokens.kind(forms.token(literal)));
        EXPECT_NE(forms.span(tokens, literal).expansion.value, 0u);
        EXPECT_EQ(tokens.scalar_spelling(forms.token(children[index])),
                  tokens.scalar_spelling(forms.token(literal)));
    }
    EXPECT_EQ(tokens.literal_integer(forms.token(children[1])), SignedMagnitude{7});
    EXPECT_EQ(tokens.literal_float32(forms.token(children[2])), 16777216.f);
    EXPECT_EQ(tokens.literal_float64(forms.token(children[3])), -1e-100);
    EXPECT_TRUE(std::signbit(tokens.literal_float32(forms.token(children[4]))));
    EXPECT_TRUE(std::signbit(tokens.literal_float64(forms.token(children[5]))));
}

TEST(SemanticEvaluation, RejectsNumericBindingNames) {
    Fixture fixture;
    Evaluator evaluator;
    auto const form{fixture.read("bad-binding", "(let ((010 2)) 010)").value().front()};
    EXPECT_FALSE(evaluator.evaluate(
        fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, form));
}
TEST(SemanticEvaluation, TracksComputedAndExpandedValues) {
    Fixture fixture;
    auto form = fixture.read("nested", "(+ 1 (* 2 3))").value().front();
    Evaluator evaluator;
    auto result =
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, form)
            .value();
    EXPECT_EQ(evaluator.integer(result), SignedMagnitude{7});
    EXPECT_EQ(evaluator.origin(result), form);
    auto templ = fixture.read("template", "`(/ input ,(* 2 4))").value().front();
    auto expanded = evaluator.quoted(
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, templ)
            .value());
    auto const literal{fixture.forms.child(expanded, 2)};
    ASSERT_EQ(fixture.tokens.kind(fixture.forms.token(literal)), TokenKind::integer);
    EXPECT_EQ(fixture.tokens.literal_integer(fixture.forms.token(literal)), SignedMagnitude{8});
    EXPECT_EQ(
        evaluator.integer(
            evaluator
                .evaluate(
                    fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, literal)
                .value()),
        SignedMagnitude{8});
    EXPECT_EQ(fixture.forms.head(fixture.strings,
                                 fixture.tokens,
                                 fixture.forms.child(fixture.forms.child(templ, 1), 2)),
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
    auto const& forms{fixture.forms};
    auto const& tokens{fixture.tokens};
    Evaluator evaluator;
    auto const parsed{
        read_forms(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, file)
            .value()};
    auto roots{forms.items(
        expand_forms(
            fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, evaluator, parsed)
            .value())};
    ASSERT_EQ(roots.size(), 2u);
    auto first{forms.children(roots[0])};
    auto second{forms.children(roots[1])};
    ASSERT_EQ(first.size(), 5u);
    ASSERT_EQ(second.size(), 3u);
    EXPECT_EQ(tokens.identifier(forms.token(first[1])), tokens.identifier(forms.token(first[4])));
    EXPECT_NE(tokens.identifier(forms.token(first[1])), tokens.identifier(forms.token(second[1])));
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(first[2])), "a");
    EXPECT_EQ(tokens.text(fixture.strings, forms.token(first[3])), "b");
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
        Evaluator evaluator;
        EXPECT_FALSE(evaluator.evaluate(fixture.diagnostics,
                                        fixture.sources,
                                        fixture.tokens,
                                        fixture.forms,
                                        fixture.read("invalid", input).value().front()));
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
        Evaluator evaluator;
        EXPECT_EQ(
            evaluator.spelling(evaluator
                                   .evaluate(fixture.diagnostics,
                                             fixture.sources,
                                             fixture.tokens,
                                             fixture.forms,
                                             fixture.read("arithmetic", test.input).value().front())
                                   .value()),
            test.result);
    }
}
TEST(SemanticEvaluation, NestedQuasiquotePreservesInnerUnquote) {
    Fixture fixture;
    auto form = fixture.read("nested", "`(a `(b ,(+ 1 2)) ,(quote c))").value().front();
    Evaluator evaluator;
    auto outer = evaluator.quoted(
        evaluator
            .evaluate(fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, form)
            .value());
    EXPECT_EQ(
        fixture.tokens.text(fixture.strings, fixture.forms.token(fixture.forms.child(outer, 2))),
        "c");
    auto inner = fixture.forms.child(fixture.forms.child(outer, 1), 1);
    EXPECT_EQ(fixture.forms.head(fixture.strings, fixture.tokens, fixture.forms.child(inner, 1)),
              "unquote");
}
TEST(SemanticEvaluation, ComputedTypeErrorUsesEntireOperandSpan) {
    Fixture fixture;
    auto form = fixture.read("types", "(+ 1 (/ 8. 2.))").value().front();
    Evaluator evaluator;
    auto const failed{evaluator.evaluate(
        fixture.diagnostics, fixture.sources, fixture.tokens, fixture.forms, form)};
    ASSERT_FALSE(failed);
    {
        auto span = fixture.diagnostics.span(failed.error());
        EXPECT_EQ(span.offset, 5u);
        EXPECT_EQ(span.end_offset, 14u);
        ASSERT_EQ(fixture.diagnostics.kind(failed.error()),
                  DiagnosticKind::incompatible_float64_operand);
        DiagnosticReader reader{fixture.diagnostics};
        reader.read<DiagnosticKind::incompatible_float64_operand>(
            [](double operand, LanguageKeyword operation) {
                EXPECT_EQ(operand, 4.0);
                EXPECT_EQ(operation, LanguageKeyword::add);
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
                             form,
                             LanguageKeyword::integer_scalar,
                             0)
                    .value()};

    ASSERT_EQ(fields
                  .validate(fixture.diagnostics,
                            fixture.sources,
                            fixture.tokens,
                            fixture.forms,
                            is_schema_integer_scalar_properties)
                  .value,
              0u);
    Evaluator evaluator;
    auto const minimum{fields
                           .required(fixture.diagnostics,
                                     fixture.sources,
                                     fixture.tokens,
                                     fixture.forms,
                                     LanguageKeyword::minimum)
                           .value()};
    EXPECT_EQ(evaluator
                  .bounded_integer(fixture.diagnostics,
                                   fixture.sources,
                                   fixture.tokens,
                                   fixture.forms,
                                   minimum,
                                   "minimum")
                  .value(),
              2);
    EXPECT_EQ(fields.optional(fixture.tokens, fixture.forms, lispb::LanguageKeyword::maximum),
              std::optional{fixture.forms.child(form, 4)});
    EXPECT_FALSE(fields.optional(fixture.tokens, fixture.forms, lispb::LanguageKeyword::step));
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
                                 form,
                                 LanguageKeyword::integer_scalar,
                                 0)};
        if (!fields) {
            return fields.error();
        }
        if (auto failure{fields->validate(fixture.diagnostics,
                                          fixture.sources,
                                          fixture.tokens,
                                          fixture.forms,
                                          is_schema_integer_scalar_properties)};
            failure.value) {
            return failure;
        }
        auto minimum{fields->required(fixture.diagnostics,
                                      fixture.sources,
                                      fixture.tokens,
                                      fixture.forms,
                                      LanguageKeyword::minimum)};
        if (!minimum) {
            return minimum.error();
        }
        return {};
    };
    auto const id{check()};
    ASSERT_NE(id.value, 0U);
    EXPECT_EQ(fixture.diagnostics.message(id), test.message);
    EXPECT_EQ(fixture.sources.location(fixture.diagnostics.span(id)).path, "fixture.lispb");
    if (test.message.starts_with("unknown property")) {
        ASSERT_EQ(fixture.diagnostics.kind(id), DiagnosticKind::unknown_property);
        DiagnosticReader reader{fixture.diagnostics};
        reader.read<DiagnosticKind::unknown_property>(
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
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::string);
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
    auto const roots{fixture.read("fixture.lispb", "#hlsl{\r\n  return Value;\r\n}hlsl#").value()};

    ASSERT_EQ(roots.size(), 1);
    EXPECT_EQ(fixture.tokens.kind(fixture.forms.token(roots[0])), TokenKind::raw_literal);
    EXPECT_EQ(fixture.tokens.tag(fixture.strings, fixture.forms.token(roots[0])), "hlsl");
    EXPECT_EQ(fixture.tokens.text(fixture.strings, fixture.forms.token(roots[0])),
              "\r\n  return Value;\r\n");

    auto const empty{fixture.read("fixture.lispb", "#cpp{}cpp#").value()};
    ASSERT_EQ(empty.size(), 1);
    EXPECT_TRUE(fixture.tokens.text(fixture.strings, fixture.forms.token(empty[0])).empty());
}

TEST(SexprReader, PreservesSourcePositionAfterRawLiteral) {
    Fixture fixture;
    auto const range{
        fixture.lex_source("fixture.lispb", "#cpp{first\nsecond}cpp#\n(next)").value()};

    ASSERT_GE(range.count, 3);
    auto const token{TokenId{range.offset + 1}};
    EXPECT_EQ(fixture.tokens.kind(token), TokenKind::left_parenthesis);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).line, 3);
    EXPECT_EQ(fixture.sources.location(fixture.tokens.span(token)).column, 1);
}

TEST(SexprReader, RawLiteralEndsAtFirstExactClosingDelimiter) {
    Fixture fixture;
    auto const range{fixture.lex_source("fixture.lispb", "#cpp{before}cpp#after").value()};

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
    auto const range{fixture.lex_source("fixture.lispb", "#c++{value}c++#").value()};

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
    EXPECT_FALSE(fixture.read("fixture.scm", GetParam().source));
}

INSTANTIATE_TEST_SUITE_P(InvalidForms,
                         SexprParenthesis,
                         ::testing::Values(InvalidParenthesisCase{"Missing", "(outer (inner)"},
                                           InvalidParenthesisCase{"Unexpected", ")"}),
                         [](auto const& info) { return info.param.name; });

}
}
