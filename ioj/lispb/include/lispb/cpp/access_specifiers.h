#pragma once

#include <ioj/virtual_array.h>

#include <lispb/language_keyword.h>

namespace lispb::cpp::ir {

struct AccessSpecifiers {
    ioj::VirtualArray<lispb::LanguageKeyword> access;
};

} // namespace lispb::cpp::ir
