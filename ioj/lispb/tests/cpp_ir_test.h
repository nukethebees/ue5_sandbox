#pragma once

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <source_location>
#include <string_view>

namespace lispb::cpp {

class CppIrTest : public testing::Test {
  protected:
    void expect_rendered(auto const& value,
                         std::string_view const expected,
                         std::source_location const location = std::source_location::current()) {
        ::testing::ScopedTrace const trace{
            location.file_name(), static_cast<int>(location.line()), "rendered C++"};
        EXPECT_EQ(renderer_.render(diagnostics_, value).value(), expected);
    }

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    CppTypes types_{strings_};
    CppIR ir_{strings_, types_};
    CppRenderer renderer_{ir_};
};

using AstTest = CppIrTest;
using ExprTest = CppIrTest;

}
