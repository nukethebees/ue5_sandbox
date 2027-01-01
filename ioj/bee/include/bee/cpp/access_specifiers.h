#pragma once

#include <ioj/virtual_array.h>

#include <bee/language_keyword.h>

namespace bee::cpp::ir {

struct AccessSpecifiers {
    ioj::VirtualArray<bee::LanguageKeyword> access;
};

} // namespace bee::cpp::ir
