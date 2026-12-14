#pragma once

#include <lispb/language_keyword.h>

#include <vector>
namespace material_synth {

struct Transforms {
    std::vector<lispb::LanguageKeyword> sources;
    std::vector<lispb::LanguageKeyword> destinations;
};

}
