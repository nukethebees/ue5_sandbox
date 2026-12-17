#pragma once
#include "test_context.h"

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
    auto render(auto const& value, std::source_location location = std::source_location::current())
        -> std::string {
        return require_success(diagnostics_, renderer_.render(value), location);
    }
    void expect_rendered(auto const& value,
                         std::string_view const expected,
                         std::source_location const location = std::source_location::current()) {
        ::testing::ScopedTrace const trace{
            location.file_name(), static_cast<int>(location.line()), "rendered C++"};
        EXPECT_EQ(render(value, location), expected);
    }

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    CppTypes types_{strings_};
    CppIR ir_{strings_, types_};
    CppRenderer renderer_{ir_, diagnostics_};
};

using AstTest = CppIrTest;
using ExprTest = CppIrTest;

}
