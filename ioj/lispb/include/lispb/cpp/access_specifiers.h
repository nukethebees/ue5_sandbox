#pragma once

#include <lispb/language_keyword.h>

#include <vector>

namespace lispb::cpp::ir {

struct AccessSpecifiers {
    std::vector<lispb::LanguageKeyword> access;
};

} // namespace lispb::cpp::ir
