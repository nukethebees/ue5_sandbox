#include <ioj/s7/interpreter.h>
#include <ioj/s7/record_reader.h>

#include <gtest/gtest.h>
#include <Records.h>

#include <string_view>

namespace lispb::tests {
using namespace ioj::s7;
using namespace codegen_compile_fixture;

template <typename T>
auto read_source(std::string_view const source) -> T {
    Interpreter interpreter;
    auto ast{interpreter.evaluate_ast(source)};
    return read<T>(ast, ast.root);
}

TEST(GeneratedS7Reader, ChecksTheAuthoredScalarDomainBeforeConstruction) {
    auto const valid{read_source<ScalarSettings>("#(:scalar-settings 100)")};
    EXPECT_EQ(valid.health.value(), 100);
    EXPECT_DEATH(read_source<ScalarSettings>("#(:scalar-settings -1)"), "");
    EXPECT_DEATH(read_source<ScalarSettings>("#(:scalar-settings 256)"), "");
    EXPECT_DEATH(read_source<ScalarSettings>("#(:scalar-settings 101)"), "");
}
}
