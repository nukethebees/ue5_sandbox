#include "gc_protection.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/sources.h>

#include "s7.h"
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace ioj::s7::tests {
void expect_error(Interpreter& interpreter,
                  std::string_view source,
                  std::string_view expected = {}) {
    SCOPED_TRACE(source);
    auto const result{interpreter.evaluate(source)};
    ASSERT_FALSE(result);
    EXPECT_FALSE(result.error().empty());
    EXPECT_TRUE(result.error().contains(expected)) << result.error();
}

class TemporaryLibrary final {
  public:
    TemporaryLibrary() {
        auto const unique_suffix{std::chrono::steady_clock::now().time_since_epoch().count()};
        FrameArray<char> buffer;
        auto const temp{temporary_directory(buffer)};
        require(temp.has_value(), "Missing temporary directory");
        FrameArray<char> name;
        auto const root{paths::join(
            *temp,
            std::format("sandbox-s7-library-{}-{}", GetCurrentProcessId(), unique_suffix),
            name)};
        root_ = files_.register_path(root);
        require(files_.create_directory(root_).has_value(), "Cannot create temporary library");
    }

    ~TemporaryLibrary() { EXPECT_TRUE(files_.remove_tree(root_)); }

    TemporaryLibrary(TemporaryLibrary const&) = delete;
    auto operator=(TemporaryLibrary const&) -> TemporaryLibrary& = delete;

    [[nodiscard]] auto path() const -> std::string_view { return files_.path(root_); }

    auto make_interpreter() const -> Interpreter {
        return Interpreter{{.script_library_root_utf8 = path()}};
    }

    void write(std::string_view relative, std::string_view source) {
        FrameArray<char> buffer;
        auto const full{paths::join(path(), relative, buffer)};
        ASSERT_TRUE(files_.create_directories(files_.register_path(paths::parent(full))));
        ASSERT_TRUE(files_.write(files_.register_path(full), source));
    }
  private:
    FileManager files_;
    FileId root_;
};

TEST(SchemeInterpreter, EvaluatesSchemeAndPreservesState) {
    Interpreter interpreter;

    auto const definition{
        interpreter.evaluate("(begin (define answer-to-everything 6) (* answer-to-everything 7))")};
    EXPECT_EQ(definition, "42");

    EXPECT_EQ(interpreter.evaluate("(+ answer-to-everything 1)"), "7");
}

TEST(SchemeInterpreter, ReportsErrorsAndRemainsUsable) {
    Interpreter interpreter;

    expect_error(interpreter, "(car 1)");
    EXPECT_EQ(interpreter.evaluate("(+ 20 22)"), "42");
}

TEST(SchemeInterpreter, InterpreterInstancesHaveIndependentState) {
    Interpreter first;
    auto const definition{first.evaluate("(begin (define private-value 17) private-value)")};
    EXPECT_TRUE(definition.has_value());

    Interpreter second;
    expect_error(second, "private-value");
}

TEST(SchemeInterpreter, LoaderContextsAreIndependent) {
    S7Sources sources;
    TemporaryLibrary first_library;
    TemporaryLibrary second_library;
    first_library.write("value.scm", "(export value) (define value 17)");
    second_library.write("value.scm", "(export value) (define value 29)");
    auto second{second_library.make_interpreter()};
    auto const lookup{[&sources](Interpreter& interpreter, TemporaryLibrary const& library) {
        auto const ast{interpreter.import_ast(sources, library.path(), "value.scm", "value")};
        EXPECT_TRUE(ast);
        return ast ? ast->integer(ast->root) : -1;
    }};
    auto first{first_library.make_interpreter()};
    EXPECT_EQ(lookup(first, first_library), 17);
    EXPECT_EQ(lookup(second, second_library), 29);
    second_library.write("value.scm", "(export value) (define value 30)");
    EXPECT_EQ(lookup(second, second_library), 29);
    auto reloaded{second_library.make_interpreter()};
    EXPECT_EQ(lookup(reloaded, second_library), 30);
}

TEST(SchemeInterpreter, RejectsUnsafeOperationsAndRemainsUsable) {
    Interpreter interpreter;
    constexpr std::array<std::string_view, 25> expressions{
        "(exit)",
        "(emergency-exit)",
        "(load \"scenario.scm\")",
        "(require 'scenario)",
        "(open-input-file \"scenario.scm\")",
        "(open-output-file \"scenario.scm\")",
        "(system \"echo unsafe\")",
        "(getenv \"PATH\")",
        "(#_open-input-file \"scenario.scm\")",
        "(#_getenv \"PATH\")",
        "(#_load \"scenario.scm\")",
        "(#_system \"echo unsafe\")",
        "((symbol-initial-value 'open-input-file) \"scenario.scm\")",
        "((#_symbol-initial-value 'getenv) \"PATH\")",
        "((eval '#_getenv) \"PATH\")",
        R"(((eval-string "#_getenv") "PATH"))",
        "(unlet (rootlet) 'load)",
        "(#_rootlet)",
        "(set! (*s7* 'scheme-version) 'r7rs)",
        "(current-input-port)",
        "(c-pointer 0)",
        "(format #t \"host output\")",
        "(delete-file \"scenario.scm\")",
        "(load \"C:/Windows/win.ini\")",
        "(load \"../../../../outside.scm\")",
    };

    for (auto const expression : expressions) {
        expect_error(interpreter, expression);
    }

    EXPECT_EQ(interpreter.evaluate("(+ 20 22)"), "42");
    EXPECT_FALSE(interpreter.evaluate("(import-module \"helper.scm\")"));
}

TEST(SchemeInterpreter, RetainsUsefulGeneralScheme) {
    Interpreter interpreter;
    auto const result{
        interpreter.evaluate("(begin"
                             "  (define (square value) (* value value))"
                             "  (define-macro (increment! place) `(set! ,place (+ ,place 1)))"
                             "  (define count 2)"
                             "  (increment! count)"
                             "  (list count"
                             "        (map square '(1 2 3 4))"
                             "        (vector-ref (vector 7 8 9) 1)"
                             "        (format #f \"value-~D\" count)))")};

    EXPECT_EQ(result, "(3 (1 4 9 16) 8 \"value-3\")");
}

TEST(SchemeInterpreter, ImportsPrivateStateAndResolvesDeclaredExports) {
    S7Sources sources;
    TemporaryLibrary library;
    library.write("counter.scm", R"(
      (export increment data current)
      (define (read-private) private)
      (define-macro (current) (list read-private))
      (define private 0)
      (define data (vector (string-copy "abc")))
      (define (increment) (set! private (+ 1 private)) private))");
    library.write("first.scm", R"(
      (import "counter.scm" (increment next) data)
      (export next)
      (string-set! (vector-ref data 0) 0 #\x)
      (next))");
    auto interpreter{library.make_interpreter()};
    auto const ast{interpreter.import_source_ast(sources,
                                                 R"(
      (import "first.scm" next)
      (import "COUNTER.scm" (data local) increment (current count))
      (define (read-private) 0)
      (export value)
      (define value (and (eq? next increment) (= (next) 2) (= (count) 2)
                         (equal? (vector-ref local 0) "abc"))))",
                                                 "entry",
                                                 "value")};
    ASSERT_TRUE(ast) << ast.error().front().message;
    EXPECT_TRUE(ast->boolean(ast->root));
    expect_error(interpreter, "next");
    expect_error(interpreter, "private");
    for (auto source : {R"((import "counter.scm" private))",
                        R"((import "counter.scm" data data))",
                        R"((define data 3) (import "counter.scm" data))",
                        R"((import "counter.scm" data) (define data 3))",
                        R"((import "missing.scm" data))"}) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(interpreter.import_source_ast(sources, source, "bad", "data"));
    }
}

TEST(SchemeInterpreter, RejectsUnsafeLibraryPathsAndCycles) {
    S7Sources sources;
    TemporaryLibrary library;
    TemporaryLibrary outside;
    library.write("a.scm", R"((import "b.scm" value) (export value))");
    library.write("b.scm", R"((import "a.scm" value) (export value))");
    library.write("plain.txt", "(export value) (define value 1)");
    outside.write("secret.scm", "(export value) (define value 2)");
    auto interpreter{library.make_interpreter()};
    for (auto path :
         {"../secret.scm", "sub/../a.scm", "C:/Windows/win.ini", "plain.txt", "missing.scm"}) {
        auto const source{std::format("(import \"{}\" value) (export value)", path)};
        EXPECT_FALSE(interpreter.import_source_ast(sources, source, "entry", "value")) << path;
    }
    auto const cycle{interpreter.import_ast(sources, library.path(), "a.scm", "value")};
    ASSERT_FALSE(cycle);
    EXPECT_TRUE(cycle.error().front().message.contains("cycle"));
    library.write("b.scm", "(export value) (define value 42)");
    EXPECT_TRUE(interpreter.import_ast(sources, library.path(), "a.scm", "value"));

    FrameArray<char> link;
    if (!CreateSymbolicLinkA(paths::join(library.path(), "outside", link).data(),
                             outside.path().data(),
                             SYMBOLIC_LINK_FLAG_DIRECTORY |
                                 SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        auto const error{GetLastError()};
        GTEST_SKIP() << "Directory symlinks unavailable: " << error;
    }

    EXPECT_FALSE(interpreter.import_ast(sources, library.path(), "outside/secret.scm", "value"));
}

TEST(SchemeInterpreter, CachedSourceRetainsOriginalBytes) {
    S7Sources sources;
    TemporaryLibrary library;
    std::string const original{"\xef\xbb\xbf(export value) (define value 42)"};
    library.write("example.scm", original);
    auto interpreter{library.make_interpreter()};
    S7FileIndex captured{S7FileIndex::Invalid};
    auto const directory{library.path()};
    ASSERT_TRUE(interpreter.import_ast(sources, directory, "example.scm", "value", &captured));
    ASSERT_NE(captured, S7FileIndex::Invalid);
    auto const first{captured};
    EXPECT_EQ(sources.source(first), original);
    library.write("example.scm", "(export value) (define value 0)");
    captured = S7FileIndex::Invalid;
    auto const cached{
        interpreter.import_ast(sources, directory, "example.scm", "value", &captured)};
    ASSERT_TRUE(cached);
    EXPECT_EQ(cached->integer(cached->root), 42);
    ASSERT_EQ(captured, first);
    EXPECT_EQ(sources.source(captured), original);
    EXPECT_EQ(sources.size(), 1u);

    auto fresh{library.make_interpreter()};
    ASSERT_TRUE(fresh.import_ast(sources, directory, "example.scm", "value", &captured));
    EXPECT_NE(captured, first);
    EXPECT_EQ(sources.source(captured), "(export value) (define value 0)");
    EXPECT_EQ(sources.source(first), original);
}

TEST(SchemeInterpreter, IndependentEntriesShareCachedDependencies) {
    S7Sources sources;
    TemporaryLibrary library;
    library.write("shared.scm", "(export value) (define value 42)");
    library.write("first.scm", R"((import "shared.scm" value) (export value))");
    library.write("second.scm",
                  R"((import "shared.scm" value) (export result) (define result (+ value 1)))");
    auto interpreter{library.make_interpreter()};
    auto first{interpreter.import_ast(sources, library.path(), "first.scm", "value")};
    ASSERT_TRUE(first);
    EXPECT_EQ(first->integer(first->root), 42);

    library.write("shared.scm", "(export value) (define value 0)");
    auto second{interpreter.import_ast(sources, library.path(), "second.scm", "result")};
    ASSERT_TRUE(second);
    EXPECT_EQ(second->integer(second->root), 43);
}

TEST(SchemeInterpreter, ThrowingHostOperationReleasesGcProtection) {
    std::unique_ptr<s7_scheme, decltype(&s7_free)> scheme{s7_init(), &s7_free};
    s7_int first_free_slot{-1};
    for (int iteration{}; iteration < 16; ++iteration) {
        bool caught{false};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
        try {
            detail::GcProtection const protected_value{scheme.get(),
                                                       s7_make_integer(scheme.get(), 42)};
            auto const slot{s7_gc_protect(scheme.get(), protected_value.get())};
            s7_gc_unprotect_at(scheme.get(), slot);
            if (first_free_slot < 0) {
                first_free_slot = slot;
            }
            EXPECT_EQ(slot, first_free_slot);
            throw std::runtime_error{"host failure"};
        } catch (std::runtime_error const&) {
            caught = true;
        }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        EXPECT_TRUE(caught);
    }
}

TEST(SchemeInterpreter, CapturedSourceUsesTheValidatedFile) {
    TemporaryLibrary library;
    std::string const original{"(define captured-value 42)"};
    library.write("capture.scm", original);
    FrameArray<char> name;
    FileManager files;
    auto const file{
        files.open_read(files.register_path(paths::join(library.path(), "capture.scm", name)),
                        ReadSharing::ReadDelete)};
    ASSERT_TRUE(file);
    FrameArray<char> resolved;
    auto const path{final_path(*file, resolved)};
    ASSERT_TRUE(path);

    FrameArray<char> renamed;
    ASSERT_TRUE(
        MoveFileA(path->data(), paths::join(library.path(), "original.scm", renamed).data()));
    library.write("capture.scm", "(getenv \"PATH\")");

    FrameArray<char> bytes;
    auto const source{files.read(*file, bytes)};
    ASSERT_TRUE(source);
    EXPECT_EQ(*source, original);
}

TEST(SchemeInterpreter, SourceLoadingPreservesReaderErrorsAndEmptyFiles) {
    S7Sources sources;
    TemporaryLibrary library;
    library.write("empty.scm", "");
    library.write("reader-error.scm", "(define missing-paren 1");
    auto interpreter{library.make_interpreter()};
    auto const empty{interpreter.import_ast(sources, library.path(), "empty.scm", "value")};
    ASSERT_FALSE(empty);
    EXPECT_TRUE(empty.error().front().message.contains("does not export"));
    auto const bad{interpreter.import_ast(sources, library.path(), "reader-error.scm", "value")};
    ASSERT_FALSE(bad);
    EXPECT_TRUE(bad.error().front().message.contains("reader-error.scm"));
    library.write("reader-error.scm", "(export repaired) (define repaired 42)");
    auto const repaired{
        interpreter.import_ast(sources, library.path(), "reader-error.scm", "repaired")};
    ASSERT_TRUE(repaired);
    EXPECT_EQ(repaired->integer(repaired->root), 42);
}

TEST(SchemeInterpreter, ImportsCapturedModuleExportsWithoutReopeningTheLabel) {
    S7Sources sources;
    Interpreter interpreter;
    auto const ast{
        interpreter.import_source_ast(sources,
                                      "\xef\xbb\xbf(export snapshot) (define snapshot '(4 2))",
                                      "captured-profile.bsave.bak",
                                      "snapshot")};
    ASSERT_TRUE(ast);
    auto const children{ast->children(ast->root)};
    ASSERT_EQ(children.size(), 2u);
    EXPECT_EQ(ast->integer(children[0]), 4);
    EXPECT_EQ(ast->integer(children[1]), 2);
    expect_error(interpreter, "private");
}

TEST(SchemeInterpreter, CapturedModulesUseNormalExportChecksAndSandboxErrors) {
    S7Sources sources;
    Interpreter interpreter;
    for (auto const source : {
             "(export value value) (define value 1)",
             "(export (rename private value)) (define private 1)",
             "(export absent)",
             "(define value 1)",
             "(export value) (define value (getenv \"PATH\"))",
             "(export value) (define value 1",
         }) {
        SCOPED_TRACE(source);
        auto const ast{interpreter.import_source_ast(sources, source, "broken.bsave.bak", "value")};
        ASSERT_FALSE(ast);
        ASSERT_FALSE(ast.error().empty());
        EXPECT_TRUE(ast.error().front().message.contains("broken.bsave.bak"))
            << ast.error().front().message;
    }
    auto const recovered{interpreter.import_source_ast(
        sources, "(export value) (define value 42)", "recovered.bsave", "value")};
    ASSERT_TRUE(recovered);
    EXPECT_EQ(recovered->integer(recovered->root), 42);
}

TEST(SchemeInterpreter, CapturedModuleOnlySnapshotsItsDiskDependency) {
    S7Sources sources;
    TemporaryLibrary library;
    std::string const inner{"(export value) (define value 42)"};
    std::string const outer{R"((import "inner.scm" value) (export value))"};
    library.write("inner.scm", inner);
    auto interpreter{library.make_interpreter()};
    auto const accepted{interpreter.import_source_ast(sources, outer, "outer.bsave", "value")};
    ASSERT_TRUE(accepted);
    EXPECT_EQ(accepted->integer(accepted->root), 42);
    ASSERT_EQ(sources.size(), 1u);
    EXPECT_EQ(paths::filename(sources.path(S7FileIndex{0})), "inner.scm");
    EXPECT_EQ(sources.source(S7FileIndex{0}), inner);
}

TEST(SchemeInterpreter, CapturedModulesApplyAstLimits) {
    S7Sources sources;
    Interpreter interpreter;
    auto const rejected{interpreter.import_source_ast(sources,
                                                      "(export value) (define value '(1 2))",
                                                      "limited.bsave",
                                                      "value",
                                                      {.max_nodes = 2})};
    ASSERT_FALSE(rejected);
    ASSERT_FALSE(rejected.error().empty());
    EXPECT_EQ(rejected.error().front().code, AstErrorCode::LimitExceeded);
}

TEST(SchemeInterpreter, InternalHooksSurviveCollectionAfterBindingsAreRevoked) {
    Interpreter interpreter;
    for (int iteration{}; iteration < 40; ++iteration) {
        auto const result{interpreter.evaluate(
            "(begin (define collected-value (make-list 10000 1)) (length collected-value))")};
        EXPECT_EQ(result, "10000");
    }
    EXPECT_FALSE(interpreter.evaluate("missing-after-collection"));
    EXPECT_EQ(interpreter.evaluate("(+ 20 22)"), "42");
}
}
