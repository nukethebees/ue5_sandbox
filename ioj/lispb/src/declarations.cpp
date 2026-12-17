#include <lispb/schema/declarations/declarations.h>

#include <lispb/language_keyword.h>

#include <cassert>
#include <utility>

namespace lispb {

auto Declarations::module_settings(ModuleHandle id) const -> ModuleSettingsId {
    switch (id.kind()) {
        case LanguageKeyword::export_cpp:
            return output_groups.settings[id];
        case LanguageKeyword::settings_module:
            return settings_modules.settings[id];
        default:
            assert(false);

            std::unreachable();
    }
}

auto Declarations::expanded_declarations(ModuleHandle const module) const
    -> std::vector<DeclarationHandle> {
    auto const authored{items(output_groups.declarations[module])};
    std::vector<DeclarationHandle> expanded;
    expanded.reserve(authored.size());

    for (auto const declaration : authored) {
        if (declaration.kind() == LanguageKeyword::tagged_union) {
            expanded.push_back(tagged_unions.tag_enum[declaration]);
        }

        expanded.push_back(declaration);
    }

    return expanded;
}

}
