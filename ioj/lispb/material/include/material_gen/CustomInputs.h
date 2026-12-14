#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <material_gen/Indices.h>

#include <vector>

namespace material_synth {
struct CustomInputs {
    auto append(lispb::StringId name, lispb::LanguageKeyword type) -> CustomInputId;

    std::vector<lispb::StringId> name;
    std::vector<lispb::LanguageKeyword> type;
};
}
