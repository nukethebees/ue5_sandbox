#include "SandboxEditor/levels/S7SchemePreviews.h"

#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"
#include "SandboxEditor/levels/S7LevelAuthoringMode.h"
#include "SandboxEditor/levels/S7LevelAuthoringSession.h"
#include "SandboxEditor/levels/S7PowerConnectionPreview.h"
#include "SandboxEditor/levels/S7SceneActors.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCoreEngine/strings.h>

#include <Editor.h>
#include <EditorModeManager.h>
#include <Engine/World.h>

#include <filesystem>
#include <utility>

namespace ioj::editor {
struct FWorldSchemePreview {
    TOptional<settings::Settings> settings;
    FString last_error;
};

static TMap<TWeakObjectPtr<UWorld>, FWorldSchemePreview> world_previews;

static auto read_preview_settings(UWorld& world) -> S7AuthoringResult<settings::Settings> {
    if (auto* level{world.GetCurrentLevel()}) {
        auto document{find_level_authoring_document(*level)};
        if (!document) {
            return std::unexpected{document.error()};
        }
        if (*document && !(*document)->source_path.IsEmpty()) {
            return read_s7_authored_input(**document).transform([&](auto&& input) {
                levels::authoring::assign_generated_entity_ids(input);
                TMap<FString, float> beam_ranges;
                for (auto const& entity : input.entities) {
                    if (entity.beam && entity.beam->max_distance) {
                        beam_ranges.Add(to_fstring(entity.id.value),
                                        entity.beam->max_distance->get());
                    }
                }

                for (auto const& binding : (*document)->entities) {
                    if (auto* turret{Cast<ATestStaticTurretsProxy>(binding.actor)}) {
                        auto const* range{beam_ranges.Find(binding.id)};
                        turret->set_script_preview_range(range ? TOptional<float>{*range}
                                                               : TOptional<float>{});
                    }
                }

                return std::move(input.settings);
            });
        }
        if (*document) {
            for (auto const& binding : (*document)->entities) {
                if (auto* turret{Cast<ATestStaticTurretsProxy>(binding.actor)}) {
                    turret->set_script_preview_range(NullOpt);
                }
            }
        }
    }

    std::filesystem::path const root{*level_scripts_directory()};
    return levels::authoring::DefinitionReader{root}
        .read_settings_file(root / "Settings/level-defaults.scm")
        .transform_error(
            [](auto const& errors) { return to_fstring(levels::format_diagnostics(errors)); });
}

void cache_scheme_preview_settings(UWorld& world, settings::Settings const& settings) {
    auto& preview{world_previews.FindOrAdd(&world)};
    preview.settings = settings;
    preview.last_error.Reset();
}

static bool reload_preview_settings(UWorld& world) {
    for (auto it{world_previews.CreateIterator()}; it; ++it) {
        if (!it.Key().IsValid()) {
            it.RemoveCurrent();
        }
    }
    auto result{read_preview_settings(world)};
    if (!result) {
        auto& preview{world_previews.FindOrAdd(&world)};
        if (result.error() != preview.last_error) {
            preview.last_error = result.error();
            UE_LOG(LogS7LevelAuthoring,
                   Warning,
                   TEXT("Scheme previews for %s: %s"),
                   *world.GetName(),
                   *preview.last_error);
        }
        return false;
    }

    cache_scheme_preview_settings(world, *result);
    return true;
}

static auto current_preview_settings(UWorld& world) -> settings::Settings const* {
    if (!world_previews.Contains(&world)) {
        reload_preview_settings(world);
    }
    return world_previews.FindChecked(&world).settings.GetPtrOrNull();
}

bool refresh_scheme_previews(UWorld& world) {
    if (!reload_preview_settings(world)) {
        return false;
    }
    for (auto* level : world.GetLevels()) {
        SceneActors{*level}.for_each_scene_actor([](auto& actor, auto) {
            if constexpr (requires { actor.refresh_preview(); }) {
                actor.refresh_preview();
            }
        });
    }
    reload_power_connection_preview(world);
    if (!IsRunningCommandlet() && GEditor && GEditor->GetEditorWorldContext().World() == &world) {
        if (auto* mode{Cast<US7LevelAuthoringMode>(
                GLevelEditorModeTools().GetActiveScriptableMode(US7LevelAuthoringMode::mode_id))}) {
            mode->refresh_collision_preview();
        }
        GEditor->RedrawLevelEditingViewports();
    }
    return true;
}

void on_scheme_preview_map_opened(UWorld& world) {
    if (world_previews.Contains(&world)) {
        refresh_scheme_previews(world);
    }
}

void register_scheme_previews() {
    scheme_preview_settings_query().BindStatic(&current_preview_settings);
    register_power_connection_preview();
}

void unregister_scheme_previews() {
    unregister_power_connection_preview();
    scheme_preview_settings_query().Unbind();
    world_previews.Empty();
}
}
