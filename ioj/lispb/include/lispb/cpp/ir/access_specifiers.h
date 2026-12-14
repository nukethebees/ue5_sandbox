#pragma once

#include <lispb/cpp/access_indentation.h>
#include <lispb/language_keyword.h>

#include <vector>

namespace lispb::cpp::ir {

struct AccessSpecifiers {
    std::vector<lispb::LanguageKeyword> access;
    std::vector<AccessIndentation> indentation;
};

} // namespace lispb::cpp::ir
