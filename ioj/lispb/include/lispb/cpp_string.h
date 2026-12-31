#pragma once

#include <ioj/string_storage.h>

#include <string_view>

namespace lispb::cpp {
void append_escaped_cpp_string(ioj::StringStorage& result, std::string_view value);
}
