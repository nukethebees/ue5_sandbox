#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>

#include <vector>
namespace material_synth {

struct Textures {
    std::vector<lispb::StringId> paths;
    std::vector<lispb::LanguageKeyword> samplers;
};

}
