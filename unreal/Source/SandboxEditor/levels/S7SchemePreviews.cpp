#include "SandboxEditor/levels/S7SchemePreviews.h"

#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCoreEngine/strings.h>

#include <filesystem>

namespace ioj::editor {
static auto shared_preview_settings(UWorld&) -> settings::Settings const* {
    static auto const loaded{[] {
        std::filesystem::path const root{*level_scripts_directory()};
        auto result{levels::authoring::DefinitionReader{root}.read_settings_file(root / "Settings/level-defaults.scm")};
        if (!result) {
            UE_LOG(LogS7LevelAuthoring, Warning, TEXT("Scheme previews: %s"),
                   *to_fstring(levels::format_diagnostics(result.error())));
        }
        return result;
    }()};
    return loaded ? &*loaded : nullptr;
}

void register_scheme_previews() {
    scheme_preview_settings_query().BindStatic(&shared_preview_settings);
}

void unregister_scheme_previews() {
    scheme_preview_settings_query().Unbind();
}
}
