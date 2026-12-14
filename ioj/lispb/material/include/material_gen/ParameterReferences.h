#pragma once

#include <lispb/language_keyword.h>
#include <material_gen/Indices.h>

#include <vector>
namespace material_synth {

struct ParameterReferences {
    std::vector<ParameterId> indices;
    std::vector<lispb::LanguageKeyword> samplers;
};

}
