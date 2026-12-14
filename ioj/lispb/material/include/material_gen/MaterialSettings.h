#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <material_gen/MaterialFlags.h>

namespace material_synth {

struct MaterialSettings {
    lispb::StringId name;
    lispb::StringId package_path;
    lispb::LanguageKeyword domain{lispb::LanguageKeyword::ui};
    lispb::LanguageKeyword blend_mode{lispb::LanguageKeyword::additive};
    lispb::LanguageKeyword shading_model{lispb::LanguageKeyword::default_lit};
    MaterialFlags flags{};
    double opacity_mask_clip_value{0.3333};
};

}
