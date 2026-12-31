#include "temporary_project.h"
#include "text_expectations.h"
#include <ioj/enum_traits.h>
#include <ioj/file_manager.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/reader.h>
#include <lispb/source_location.h>
#include <lispb/source_span.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/token_kind.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {
namespace {

TEST(TypeId, PreservesCanonicalTypeEncodings) {
    static_assert(sizeof(TypeId) == 4 && TypeId::storage.encoded_bits == 32);
    constexpr auto expected = [](TypeKind kind, std::uint32_t payload) {
        return (std::uint32_t{std::to_underlying(kind)} << 24) | payload;
    };
    constexpr auto singleton = [](TypeId id, std::uint32_t raw) {
        return id.is_valid() && id.raw_value() == raw && !TypeId::from_raw(raw | 1u).is_valid();
    };
    static_assert(singleton(TypeId::make_boolean(), 0));
    static_assert(singleton(TypeId::make_export_cpp(), expected(TypeKind::ExportCpp, 0)));
    static_assert(singleton(TypeId::make_export_s7(), expected(TypeKind::ExportS7, 0)));
    static_assert(singleton(TypeId::make_nil(), expected(TypeKind::Nil, 0)));
    static_assert(TypeId::make_nil() == TypeId::make_nil());

    constexpr TypeLocalIdx last{0xffffff};
    constexpr auto floating{TypeId::make_floating_point_scalar(last)};
    constexpr auto enumeration{TypeId::make_enumeration(last)};
    constexpr auto integer{TypeId::make_integer_scalar(last)};
    constexpr auto record{TypeId::make_record(last)};
    constexpr auto table{TypeId::make_table(last)};
    constexpr auto tagged{TypeId::make_tagged_union(last)};
    constexpr auto array{TypeId::make_enum_array(last)};

    constexpr auto indexed = [=](TypeId id, TypeKind kind, TypeLocalIdx decoded) {
        return id.raw_value() == expected(kind, 0xffffff) && decoded == last;
    };
    static_assert(
        indexed(floating, TypeKind::FloatingPointScalar, floating.floating_point_scalar()));
    static_assert(indexed(enumeration, TypeKind::Enumeration, enumeration.enumeration()));
    static_assert(indexed(integer, TypeKind::IntegerScalar, integer.integer_scalar()));
    static_assert(indexed(record, TypeKind::Record, record.record()));
    static_assert(indexed(table, TypeKind::Table, table.table()));
    static_assert(indexed(tagged, TypeKind::TaggedUnion, tagged.tagged_union()));
    static_assert(indexed(array, TypeKind::EnumArray, array.enum_array()));

    constexpr auto narrow{TypeId::make_signed_integer(BitWidth{1})};
    constexpr auto wide{TypeId::make_unsigned_integer(BitWidth{64})};
    static_assert(narrow.is_valid() && narrow.raw_value() == expected(TypeKind::SignedInteger, 1));
    static_assert(wide.is_valid() && wide.raw_value() == expected(TypeKind::UnsignedInteger, 64));
    static_assert(narrow.signed_integer().value() == 1);
    static_assert(wide.unsigned_integer().value() == 64);
    static_assert(is_integer(narrow.kind()) && is_fundamental_integer(narrow.kind()));
    static_assert(is_integer(wide.kind()) && is_fundamental_integer(wide.kind()));
    static_assert(is_integer(integer.kind()) && !is_fundamental_integer(integer.kind()));
    static_assert(!is_integer(floating.kind()) && !is_fundamental_integer(floating.kind()));

    constexpr auto binary32{TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary32)};
    constexpr auto binary64{TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary64)};
    static_assert(binary32.is_valid() &&
                  binary32.raw_value() == expected(TypeKind::FloatingPoint, 0));
    static_assert(binary64.is_valid() &&
                  binary64.raw_value() == expected(TypeKind::FloatingPoint, 1));
    static_assert(binary32.floating_point() == FloatingPointFormat::Ieee754Binary32);
    static_assert(binary64.floating_point() == FloatingPointFormat::Ieee754Binary64);
    static_assert(is_floating_point(floating.kind()) && is_floating_point(binary32.kind()));
    static_assert(!is_floating_point(integer.kind()) && !is_floating_point(wide.kind()));

    static_assert(!TypeId::from_raw(expected(TypeKind::SignedInteger, 0)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::UnsignedInteger, 0)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::SignedInteger, 65)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::UnsignedInteger, 65)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::SignedInteger, 0x81)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::UnsignedInteger, 0x800040)).is_valid());
    static_assert(!TypeId::from_raw(expected(TypeKind::FloatingPoint, 2)).is_valid());
    constexpr auto first_unassigned{std::to_underlying(ioj::enum_max<TypeKind>) + 1u};
    static_assert(!TypeId::from_raw(first_unassigned << 24).is_valid());
    static_assert(!TypeId::from_raw(0x80000000).is_valid());
}

TEST(TypeGraph, ResolvesFundamentalTypesWithoutRegistration) {
    ioj::Strings strings;
    TypeGraph const graph{strings};
    EXPECT_FALSE(graph.is_signed_integer(TypeId::make_boolean()));

    for (std::uint8_t bits{1}; bits <= 64; ++bits) {
        auto const signed_id{TypeId::make_signed_integer(BitWidth{bits})};
        auto const unsigned_id{TypeId::make_unsigned_integer(BitWidth{bits})};
        EXPECT_EQ(graph.bit_width(signed_id), bits);
        EXPECT_EQ(graph.bit_width(unsigned_id), bits);
        EXPECT_TRUE(graph.is_signed_integer(signed_id));
        EXPECT_FALSE(graph.is_signed_integer(unsigned_id));
    }

    for (auto format :
         {FloatingPointFormat::Ieee754Binary32, FloatingPointFormat::Ieee754Binary64}) {
        auto const id{TypeId::make_floating_point(format)};
        EXPECT_EQ(graph.floating_point_format(id), format);
        EXPECT_EQ(graph.bit_width(id), format == FloatingPointFormat::Ieee754Binary32 ? 32u : 64u);
    }

    EXPECT_TRUE(std::ranges::none_of(graph.types(), [](TypeId id) {
        return is_fundamental_integer(id.kind()) || id.kind() == TypeKind::FloatingPoint;
    }));
}

TEST(Forms, PreservesKindsStructureAndSourceSpans) {
    constexpr FormId first{0, FormKind::Symbol};
    constexpr FormId last{0xffffff, FormKind::List};
    static_assert(sizeof(FormId) == 4);
    static_assert(!FormId{}.is_valid() && FormId{}.raw_value() == 0xffffffff);
    static_assert(first.is_valid() && first.index() == 0 && first.kind() == FormKind::Symbol);
    static_assert(last.is_valid() && last.index() == 0xffffff && last.kind() == FormKind::List);

    ioj::Strings strings;
    Diagnostics diagnostics{strings};
    Sources sources{strings};
    Tokens tokens;
    Forms forms{tokens};
    auto const file{
        sources.add("forms.lispb", R"(() (name 1i32 2f32 3.0f64 true "text" #cpp{x}cpp#))")};
    auto const parsed{read_forms(diagnostics, strings, sources, tokens, forms, file)};
    ASSERT_TRUE(parsed);

    auto const roots{forms.ids(*parsed)};
    ASSERT_EQ(roots.size(), 2u);
    ASSERT_EQ(roots[0].kind(), FormKind::List);
    EXPECT_TRUE(forms.children(roots[0]).empty());
    EXPECT_FALSE(roots[0].is_leaf());
    ASSERT_EQ(roots[1].kind(), FormKind::List);

    constexpr std::array kinds{FormKind::Symbol,
                               FormKind::Integer,
                               FormKind::Float32,
                               FormKind::Float64,
                               FormKind::Boolean,
                               FormKind::String,
                               FormKind::RawLiteral};
    auto const children{forms.children(roots[1])};
    ASSERT_EQ(children.size(), kinds.size());
    for (std::uint32_t i{}; i < kinds.size(); ++i) {
        EXPECT_EQ(children[i].kind(), kinds[i]);
    }

    EXPECT_EQ(tokens.kind(forms.token(roots[0])), TokenKind::LeftParenthesis);
    EXPECT_EQ(tokens.text_id(forms.token(children[0])), strings.intern("name"));
    auto const list_span{forms.span(roots[0])};
    auto const leaf_span{forms.span(children[0])};
    EXPECT_EQ(list_span.offset, 0u);
    EXPECT_EQ(list_span.end_offset, 2u);
    EXPECT_EQ(leaf_span.offset, 4u);
    EXPECT_EQ(leaf_span.end_offset, 8u);
}

TEST(Forms, ReadsEmbeddedSourceAndFormatsItsPath) {
    ioj::Strings strings;
    Diagnostics diagnostics{strings};
    Sources sources{strings};
    Tokens tokens;
    Forms forms{tokens};
    auto const file{sources.add("a.lb", "x\n y")};
    auto const parsed{read_forms(diagnostics, strings, sources, tokens, forms, file)};
    ASSERT_TRUE(parsed);

    auto const roots{forms.ids(*parsed)};
    ASSERT_EQ(roots.size(), 2u);
    EXPECT_EQ(tokens.text_id(forms.token(roots[0])), strings.intern("x"));
    EXPECT_EQ(tokens.text_id(forms.token(roots[1])), strings.intern("y"));
    EXPECT_EQ(format_location(sources, forms.span(roots[1])), "a.lb:2:2");
}

TEST(Forms, PreservesExpansionProvenanceForSharedTokens) {
    ioj::Strings strings;
    Tokens tokens;
    Forms forms{tokens};
    constexpr SourceSpan original{SourceFileId{0}, 4, 8, ExpansionId{0}};
    auto const token{tokens.add(strings, TokenKind::Symbol, strings.intern("name"), original)};
    auto const first{forms.add_leaf(token, FormKind::Symbol, ExpansionId{1})};
    auto const second{forms.add_leaf(token, FormKind::Symbol, ExpansionId{2})};
    auto const untraced{forms.add_leaf(token, FormKind::Symbol)};

    EXPECT_EQ(forms.token_span(first).expansion, ExpansionId{1});
    EXPECT_EQ(forms.token_span(second).expansion, ExpansionId{2});
    EXPECT_EQ(forms.token_span(untraced).expansion, original.expansion);
    for (auto const id : std::array{first, second, untraced}) {
        EXPECT_EQ(forms.token(id), token);
    }
}

TEST(InterpreterDeathTest, RequiresRepresentableIntermediateResults) {
    struct Case {
        std::string_view source;
        std::string_view message;
    };
    constexpr Case cases[]{
        {"(+ 127i8 1i8 -1i8)", "integer arithmetic overflow"},
        {"(- 0u8 1u8)", "integer arithmetic overflow"},
        {"(+ 18446744073709551615u64 1u64)", "integer arithmetic overflow"},
        {"(* 18446744073709551615u64 2u64)", "integer arithmetic overflow"},
        {"(/ -9223372036854775808i64 -1i64)", "integer arithmetic overflow"},
        {"(* 3e38f32 2f32)", "floating arithmetic overflow"},
    };

    test_support::TemporaryProject files{"compiler", "overflow"};
    constexpr std::string_view sources[]{"expression.lispb"};
    Compiler compiler;
    for (auto const& test : cases) {
        SCOPED_TRACE(test.source);
        files.write("expression.lispb", test.source);
        EXPECT_DEATH(static_cast<void>(compiler.compile(sources, files.root())),
                     std::string{test.message});
    }
}

TEST(Compiler, EmitsEvaluatedDefaultsAndSplicedMembers) {
    Compiler compiler;
    constexpr std::string_view sources[]{"ioj/lispb/tests/cases/values.lispb",
                                         "lispb/schema/common-scalars.lispb"};
    auto const result{compiler.compile(sources, IOJ_PROJECT_SOURCE_DIR)};
    ASSERT_TRUE(result);
    ASSERT_EQ(result->paths.size(), 1u);
    EXPECT_EQ(result->files.path(result->paths[0]), "Values.h");

    test_support::expect_contains_all(result->storage.view(result->contents[0]),
                                      {
                                          "std::int32_t decimal_count{10};",
                                          "std::int32_t binary_count{-10};",
                                          "std::uint16_t mask{255};",
                                          "quotient{-2};",
                                          "difference{3};",
                                          "module_alias{12};",
                                          "local_alias{32};",
                                          "computed_head{12};",
                                          "shadowed{12};",
                                          "empty_scope{7};",
                                          "parallel{24};",
                                          "restored{15};",
                                          "std::int64_t minimum{(-9223372036854775807",
                                          " - 1)};",
                                          "float direct{16777216.0f};",
                                          "float evaluated{16777216.0f};",
                                          "float generated{16777216.0f};",
                                          "float defined{16777216.0f};",
                                          "float per_step{0.0f};",
                                          "double wide{16777217.0};",
                                          "double exponential{1000.0};",
                                          "float narrow_zero{-0.0f};",
                                          "double wide_zero{-0.0};",
                                          "float narrow_default{};",
                                          "double wide_default{};",
                                          "std::int32_t first{1};",
                                          "std::int32_t second{2};",
                                          "std::int32_t outer{3};",
                                          "std::uint16_t standalone{3};",
                                      });
}

TEST(Compiler, RejectsInvalidLiteralsArithmeticAndMacroBodies) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view source;
        K kind;
    };
    constexpr Case cases[]{
        {"(define x 1)", K::InvalidNumericLiteral},
        {"(define x 1.0)", K::InvalidNumericLiteral},
        {"(define x 1e3)", K::InvalidNumericLiteral},
        {"(define x 1i0)", K::InvalidNumericLiteral},
        {"(define x 1u65)", K::InvalidNumericLiteral},
        {"(define x 1i08)", K::InvalidNumericLiteral},
        {"(define x -1u8)", K::IntegerLiteralOutOfRange},
        {"(define x 128i8)", K::IntegerLiteralOutOfRange},
        {"(define x (+))", K::ExpectsAtLeastOperandsGot},
        {"(define x (*))", K::ExpectsAtLeastOperandsGot},
        {"(define x (- 1i8))", K::ExpectsAtLeastOperandsGot},
        {"(define x (+ 1i8 1i16))", K::IncompatibleOperand},
        {"(define x (+ 1i8 1u8))", K::IncompatibleOperand},
        {"(define x (+ 1i8 1f32))", K::IncompatibleOperand},
        {"(define x (+ 1f32 1e0f64))", K::IncompatibleOperand},
        {"(define x (+ true false))", K::ExpectedNumberGot},
        {R"((define x (+ "a" "b")))", K::ExpectedNumberGot},
        {"(define x (/ 2i32 0i32))", K::IntegerDivisionByZero},
        {"(define x (/ 1f32 -0f32))", K::Float32DivisionByZero},
        {"(define x (/ 1f64 0f64))", K::Float64DivisionByZero},
        {"(define x (let ()))", K::PositionalCount},
        {"(define x (let () 1i32 2i32))", K::PositionalCount},
        {"(define x (let y 1i32))", K::MustBeAList},
        {"(define x (let (y) 1i32))", K::InvalidBindingDeclaration},
        {"(define x (let ((y)) 1i32))", K::InvalidBindingDeclaration},
        {"(define x (let ((y 1i32 2i32)) 1i32))", K::InvalidBindingDeclaration},
        {"(define x (let ((\"y\" 1i32)) 1i32))", K::InvalidBindingDeclaration},
        {"(defmacro let () '1i32)", K::InvalidMacroName},
        {"(defmacro calc () (+ 1i32 2i32)) (calc)", K::UnknownEvaluationForm},
        {"(define item 'name) (defmacro fetch () item) (fetch)", K::UnboundSymbol},
        {"(defmacro keep (x &rest x) x)", K::InvalidOrDuplicateMacroParameter},
        {"(defmacro keep (&rest x y) x)", K::RestRequiresOneFinalParameter},
        {"(defmacro keep (x &rest xs) x) (keep)", K::MacroExpectsArguments},
        {"(defmacro keep (x y) x) (keep 1i32 2i32 3i32)", K::MacroExpectsArguments},
    };

    test_support::TemporaryProject files{"compiler", "expressions"};
    constexpr std::string_view sources[]{"expression.lispb"};
    Compiler compiler;
    for (auto const& test : cases) {
        SCOPED_TRACE(test.source);
        files.write("expression.lispb", test.source);
        auto const result{compiler.compile(sources, files.root())};
        ASSERT_FALSE(result);
        EXPECT_EQ(compiler.diagnostics().kind(result.error()), test.kind);
    }
}

TEST(Compiler, IdentifiesOffendingSyntaxPropertiesAndComputedOperands) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view source;
        std::string_view offending;
        K kind;
        std::string_view message;
    };
    constexpr Case cases[]{
        {"(define x\n  0b102u32)", "0b102u32", K::InvalidIntegerLiteral, "invalid integer literal"},
        {"(define x\n  1e+f64)",
         "1e+f64",
         K::InvalidFloatingPointLiteral,
         "invalid floating-point literal"},
        {"(define x\n  3.5e38f32)",
         "3.5e38f32",
         K::Float32LiteralOutOfRange,
         "float32 literal out of range"},
        {"(record item (member x bool :default\n  #cpp{false",
         "#cpp{",
         K::UnterminatedRawLiteralExpected,
         "unterminated raw literal '#cpp{'; expected '}cpp#'"},
        {"\n  (record item", "(", K::ExpectedClosingParenthesis, "expected ')' after expression"},
        {"(record item)\n  )", ")", K::ExpectedExpression, "expected an expression"},
        {"(record item)\n  (define item 1i32)",
         "(define item 1i32)",
         K::DuplicateBinding,
         "duplicate binding 'item'"},
        {"\n  (define item 1i32) (defmacro item (x) x)",
         "(define item 1i32)",
         K::DuplicateBinding,
         "duplicate binding 'item'"},
        {"(defmacro keep (x) x) (defmacro keep (x\n  x) x)",
         "x",
         K::InvalidOrDuplicateMacroParameter,
         "invalid or duplicate macro parameter"},
        {"(define result (let ((+ 1i32)) (\n  + 2i32 3i32)))",
         "+",
         K::ExpectedCallableGot,
         "expected callable, got 1i32"},
        {"(define result (\n  missing 1i32))",
         "missing",
         K::UnboundSymbol,
         "unbound symbol 'missing'"},
        {"(define result (1i32\n  missing))",
         "missing",
         K::UnboundSymbol,
         "unbound symbol 'missing'"},
        {"(define divide /) (define result\n  (divide 8i32))",
         "(divide 8i32)",
         K::ExpectsAtLeastOperandsGot,
         "/ expects at least 2 operands, got 1"},
        {"(define add +) (define result (add 8i32\n  4.0f64))",
         "4.0f64",
         K::IncompatibleOperand,
         "incompatible operand 4f64 for +"},
        {"(define result (let ((x 1i32) (\n  x 2i32)) x))",
         "x",
         K::DuplicateBinding,
         "duplicate binding 'x'"},
        {"(define result (let ((x 1i32) (y\n  x)) y))",
         "x",
         K::UnboundSymbol,
         "unbound symbol 'x'"},
        {"(integer-scalar index\n  :typo 1u32)",
         ":typo",
         K::UnknownProperty,
         "unknown property ':typo'"},
        {"(integer-scalar index\n  :minimum)",
         ":minimum",
         K::PropertyRequiresAValue,
         "property ':minimum' requires a value"},
        {"(integer-scalar index\n  :minimum :maximum 2u32)",
         ":minimum",
         K::PropertyRequiresAValue,
         "property ':minimum' requires a value"},
        {"(integer-scalar index :minimum 1u32 ((quote\n  minimum) 2u32))",
         "minimum",
         K::DuplicateProperty,
         "duplicate property ':minimum'"},
        {"(integer-scalar index :signed false\n  :signed true)",
         ":signed",
         K::DuplicateProperty,
         "duplicate property ':signed'"},
        {"\n  (floating-point single)",
         "(",
         K::MissingRequiredProperty,
         "missing required property ':format'"},
        {"(define x (+ 1i32\n  (/ 8.f64 2.f64)))",
         "(/ 8.f64 2.f64)",
         K::IncompatibleOperand,
         "incompatible operand 4f64 for +"},
        {"(define sum\n  (+ 1i32 2i32))\n(define result (+ 1.0f64 sum))",
         "(+ 1i32 2i32)",
         K::IncompatibleOperand,
         "incompatible operand 3i32 for +"},
    };

    test_support::TemporaryProject files{"compiler", "diagnostics"};
    constexpr std::string_view sources[]{"input.lispb"};
    Compiler compiler;
    auto const& diagnostics{compiler.diagnostics()};
    for (auto const& test : cases) {
        SCOPED_TRACE(test.source);
        files.write("input.lispb", test.source);
        auto const result{compiler.compile(sources, files.root())};
        ASSERT_FALSE(result);
        EXPECT_EQ(diagnostics.kind(result.error()), test.kind);

        auto const span{diagnostics.span(result.error())};
        EXPECT_EQ(test.source.substr(span.offset, span.end_offset - span.offset), test.offending);
        auto const messages{diagnostics.render(compiler.sources(), compiler.expansions())};
        ASSERT_EQ(messages.size(), 1u);
        EXPECT_EQ(messages.front(), std::format("input.lispb:2:3: error: {}", test.message));
    }
}

TEST(Compiler, EmitsRecordDefaultsPostsAndMatchingNativeAndSchemeExports) {
    Compiler compiler;
    constexpr std::string_view sources[]{"ioj/lispb/tests/cases/exports.lispb",
                                         "lispb/schema/common-scalars.lispb"};
    auto const result{compiler.compile(sources, IOJ_PROJECT_SOURCE_DIR)};
    ASSERT_TRUE(result);
    ASSERT_EQ(result->paths.size(), 6u);
    auto const name = [&](ioj::FileId id) { return result->files.path(id); };
    EXPECT_FALSE(std::ranges::contains(result->paths, "Unused.h", name));

    auto const output = [&](std::string_view path) -> std::string_view {
        auto const file{std::ranges::find(result->paths, path, name)};
        if (file == result->paths.end()) {
            ADD_FAILURE() << "Missing output " << path;
            return {};
        }

        return result->storage.view(
            result->contents[static_cast<std::uint32_t>(file - result->paths.begin())]);
    };

    auto const records{output("Records.h")};
    test_support::expect_contains_all(records,
                                      {
                                          "class Forward;",
                                          "#include <cstdint>",
                                          "#include \"EngineInteger.h\"",
                                          "int32 engine_value{};",
                                          "std::uint16_t unsigned_value{};",
                                          "count{};",
                                          "selected{5};",
                                          "active{};",
                                          "inner{};",
                                          "struct Alpha {\n    int first;\n    int last;\n};",
                                          "struct Beta {\n    int middle;\n};",
                                      });
    EXPECT_EQ(records.find("int first;"), records.rfind("int first;"));
    EXPECT_EQ(records.find("int last;"), records.rfind("int last;"));

    test_support::expect_contains_all(output("Inputs.h"),
                                      {
                                          "RecordSchema<Point>",
                                          R"(field_names{"x", "y"})",
                                          "positional{true}",
                                          "RecordSchema<Settings>",
                                          "field_names{\"active\"}",
                                          "RecordSchema<CopyWith>",
                                          "field_names{\"enabled\"}",
                                          "using Bindings = EnumArray<std::int32_t, Mapping>",
                                          "RecordSchema<Bindings>",
                                          "EnumArrayProjection<Mapping>",
                                          R"("General.Pause", "Flight.Boost")",
                                      });
    EXPECT_TRUE(output("Fields.h").contains("#include \"Inputs.h\""));
    EXPECT_TRUE(output("Fields.generated_static_checks.h")
                    .contains("static_assert(ioj::valid_packed_value_layout<Flags>());"));

    auto const record_constructors{output("records.scm")};
    test_support::expect_contains_all(
        record_constructors,
        {
            "(export point settings)",
            "(define point (ioj-constructor :point #(:x :y) #t))",
            "(define settings (ioj-constructor :settings #(:active) #f))",
        });
    EXPECT_FALSE(record_constructors.contains("bindings"));
    EXPECT_FALSE(record_constructors.contains("copy-with"));

    auto const input_constructors{output("inputs.scm")};
    test_support::expect_contains_all(
        input_constructors,
        {
            "(export bindings)",
            "(define bindings (ioj-constructor :bindings #(:General.Pause :Flight.Boost) #f))",
        });
    EXPECT_FALSE(input_constructors.contains("point"));
    EXPECT_FALSE(input_constructors.contains("settings"));
    EXPECT_FALSE(input_constructors.contains("copy-with"));
}

TEST(Compiler, RejectsReservedSchemeConstructorNames) {
    test_support::TemporaryProject files{"compiler", "reserved"};
    files.write("reserved.lispb", R"(
        (record copy-with)
        (export-cpp (header "Reserved.h" copy-with))
        (export-s7 (constructors "reserved.scm" copy-with)))");

    Compiler compiler;
    constexpr std::string_view sources[]{"reserved.lispb"};
    auto const result{compiler.compile(sources, files.root())};
    ASSERT_FALSE(result);
    auto const& diagnostics{compiler.diagnostics()};
    EXPECT_EQ(diagnostics.kind(result.error()), DiagnosticKind::DuplicateS7RecordFunction);
    auto const messages{diagnostics.render(compiler.sources(), compiler.expansions())};
    ASSERT_FALSE(messages.empty());
    EXPECT_TRUE(messages.front().contains("copy-with"));
}

TEST(Compiler, RejectsDuplicateSchemeTagsAcrossModules) {
    test_support::TemporaryProject files{"compiler", "duplicate-tags"};
    files.write("first.lispb", R"(
        (record config)
        (export-cpp (header "First.h" (namespace "first" config)))
        (export-s7 (constructors "first.scm" config)))");
    files.write("second.lispb", R"(
        (record config)
        (export-cpp (header "Second.h" (namespace "second" config)))
        (export-s7 (constructors "second.scm" config)))");

    Compiler compiler;
    constexpr std::string_view sources[]{"first.lispb", "second.lispb"};
    auto const result{compiler.compile(sources, files.root())};
    ASSERT_FALSE(result);
    EXPECT_EQ(compiler.diagnostics().kind(result.error()), DiagnosticKind::DuplicateS7RecordTag);
}

TEST(Compiler, RejectsRecordTableCyclesWithAndWithoutExports) {
    test_support::TemporaryProject files{"compiler", "cycle"};
    constexpr std::string_view sources[]{"cycle.lispb"};
    Compiler compiler;
    for (auto exports : {"",
                         R"((export-cpp (header "All.h" (namespace "data" item rows))))",
                         R"((export-cpp
               (header "Item.h" (namespace "data" item))
               (header "Rows.h" (namespace "data" rows))))"}) {
        SCOPED_TRACE(exports);
        files.write("cycle.lispb",
                    std::format(R"(
            (record item (member rows rows))
            (table rows (column items item))
            {})",
                                exports));

        auto const result{compiler.compile(sources, files.root())};
        ASSERT_FALSE(result);
        auto const& diagnostics{compiler.diagnostics()};
        EXPECT_EQ(diagnostics.kind(result.error()), DiagnosticKind::CyclicDeclaration);
        auto const messages{diagnostics.render(compiler.sources(), compiler.expansions())};
        ASSERT_FALSE(messages.empty());
        EXPECT_TRUE(messages.front().contains("item -> rows -> item"));
    }
}

TEST(Compiler, RecompilesChangedSourcesAndRetainsEarlierOutput) {
    test_support::TemporaryProject files{"compiler", "recompile"};
    files.write("values.lispb", R"(
(record before)

(export-cpp (header "Values.h" before))
)");

    Compiler compiler;
    constexpr std::string_view sources[]{"values.lispb"};
    auto const base{files.root()};
    auto const before{compiler.compile(sources, base)};
    ASSERT_TRUE(before);
    auto const& original{*before};

    files.write("values.lispb", R"(
(record after)

(export-cpp (header "Values.h" after))
)");
    auto const compile_text = [&] {
        auto compiled{compiler.compile(sources, base).value()};
        return std::string{compiled.storage.view(compiled.contents[0])};
    };
    auto const changed{compile_text()};
    EXPECT_TRUE(original.storage.view(original.contents[0]).contains("struct Before"));
    EXPECT_TRUE(changed.contains("struct After"));
    EXPECT_EQ(compile_text(), changed);

    EXPECT_TRUE(files.missing("Values.h"));
}

TEST(Compiler, ClearsDiagnosticsOnRetry) {
    test_support::TemporaryProject files{"compiler", "passes"};
    files.write("first.lispb", ")");
    files.write("last.lispb", "1e9999f64");
    Compiler compiler;
    auto& diagnostics{compiler.diagnostics()};
    constexpr std::string_view sources[]{"first.lispb", "last.lispb"};
    auto const base{files.root()};
    auto lexical{compiler.compile(sources, base)};
    ASSERT_FALSE(lexical);
    files.write("last.lispb", "");
    auto syntax{compiler.compile(sources, base)};
    ASSERT_FALSE(syntax);
    EXPECT_EQ(diagnostics.size(), 1u);
    EXPECT_EQ(diagnostics.kind(syntax.error()), DiagnosticKind::ExpectedExpression);
    files.write("first.lispb", "");
    EXPECT_TRUE(compiler.compile(sources, base));
    EXPECT_EQ(diagnostics.size(), 0u);
}

TEST(Compiler, RendersNestedMacroExpansionsAfterCompilationFails) {
    test_support::TemporaryProject files{"compiler", "macro-trace"};
    files.write("macros.lispb",
                "(defmacro inner () 1i32)\n"
                "(defmacro outer () '(inner))");
    files.write("entry.lispb", "(import macros outer)\n(outer)");

    Compiler compiler;
    auto& diagnostics{compiler.diagnostics()};
    constexpr std::string_view sources[]{"entry.lispb", "macros.lispb"};
    auto const result{compiler.compile(sources, files.root())};
    ASSERT_FALSE(result);

    auto const messages{diagnostics.render(compiler.sources(), compiler.expansions())};
    ASSERT_EQ(messages.size(), 1u);
    EXPECT_EQ(messages.front(),
              "macros.lispb:1:20: error: macro must return syntax\n"
              "  macro 'inner' defined at macros.lispb:1:20\n"
              "  expanded at macros.lispb:2:21\n"
              "  macro 'outer' defined at macros.lispb:2:20\n"
              "  expanded at entry.lispb:2:1");
}

TEST(Compiler, RoutesExpandedDeclarationsFromOneModuleToBothOutputs) {
    test_support::TemporaryProject files{"compiler", "mixed"};
    files.write("macros.lispb", "(defmacro keep (value) value)");
    files.write("mixed.lispb", R"(
        (import macros keep)
(keep (record value)) (keep (export-cpp (header "Values.h" value)))
(keep (record other)) (keep (export-cpp (header "Other.h" other)))
    )");

    Compiler compiler;
    constexpr std::string_view sources[]{"mixed.lispb", "macros.lispb"};
    ioj::FrameArray<char> directory;
    PublicationOptions publication{.path_base = files.root(),
                                   .output_root =
                                       ioj::paths::join(files.root(), "generated", directory)};
    auto const compiled{compiler.compile(sources, publication.path_base).value()};
    ASSERT_EQ(compiled.paths.size(), 2u);
    ASSERT_EQ(publish(compiler.diagnostics(), compiled, publication), DiagnosticId{});
    EXPECT_TRUE(files.read("generated/Values.h").contains("struct Value"));
    EXPECT_TRUE(files.read("generated/Other.h").contains("struct Other"));

    auto output{compiler.compile(sources, publication.path_base).value()};
    ASSERT_EQ(output.paths.size(), 2u);
    EXPECT_TRUE(
        compare_files(compiler.diagnostics(), output, publication).value().outdated.empty());

    publication.output_root = ioj::paths::join(files.root(), "collision", directory);
    output.paths.push_back(output.files.register_path("Values.h"));
    output.contents.emplace_back();
    auto failure{publish(compiler.diagnostics(), output, publication)};
    ASSERT_NE(failure, DiagnosticId{});
    EXPECT_EQ(compiler.diagnostics().kind(failure), DiagnosticKind::DuplicateGeneratedOutputPath);
    EXPECT_TRUE(files.missing("collision/Values.h"));
    EXPECT_TRUE(files.missing("collision/Other.h"));
}

}
}
