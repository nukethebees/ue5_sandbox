#include "SandboxShaders/GpuStarfield/GpuStarfieldActor.h"

#include <ioj/paths.h>

#include <SandboxCore/PathConversion.h>

#if WITH_EDITOR
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/settings_parser.h>
#include <ioj/s7/sources.h>

#include <SandboxCore/editor_paths.h>

#include <Engine/World.h>
#include <Misc/Paths.h>
#include <UObject/UnrealType.h>

DEFINE_LOG_CATEGORY_STATIC(LogGpuStarfieldSettings, Log, All);
#endif

namespace ioj {
AGpuStarfieldActor::AGpuStarfieldActor() {
    settings_file.FilePath = to_unreal_path(paths::level_defaults(paths::level_scripts({})));
    PrimaryActorTick.bCanEverTick = false;

    starfield_component_ = CreateDefaultSubobject<UGpuStarfieldComponent>(TEXT("GpuStarfield"));
    SetRootComponent(starfield_component_);
}

#if WITH_EDITOR
void AGpuStarfieldActor::PostRegisterAllComponents() {
    Super::PostRegisterAllComponents();
    if (GetWorld() && !GetWorld()->IsGameWorld()) {
        load_preview_settings();
    }
}

void AGpuStarfieldActor::PostEditChangeProperty(FPropertyChangedEvent& event) {
    if (event.GetMemberPropertyName() ==
        GET_MEMBER_NAME_CHECKED(AGpuStarfieldActor, settings_file)) {
        auto& path{settings_file.FilePath};
        auto const repository{editor::repository_directory()};
        if (!FPaths::IsRelative(path) && FPaths::IsUnderDirectory(path, repository)) {
            FPaths::MakePathRelativeTo(path, *repository);
        }
    }

    Super::PostEditChangeProperty(event);
}

void AGpuStarfieldActor::load_preview_settings() {
    auto const root{editor::level_scripts_directory()};
    auto const path{
        FPaths::ConvertRelativePathToFull(editor::repository_directory(), settings_file.FilePath)};
    std::filesystem::path const file{*path};
    s7::S7Sources sources;
    auto const settings{levels::authoring::DefinitionReader{std::filesystem::path{*root}}
                            .read_script_file(sources, file, "game-settings")
                            .and_then([&](s7::Ast const& ast) {
                                return levels::with_source_path(
                                    levels::authoring::parse_settings(ast, ast.root), file);
                            })};
    if (!settings) {
        auto const error{levels::format_diagnostics(settings.error())};
        UE_LOG(LogGpuStarfieldSettings, Error, TEXT("%s"), UTF8_TO_TCHAR(error.c_str()));
        return;
    }

    set_starfield_settings(settings->starfield);
}

#endif

void AGpuStarfieldActor::set_starfield_settings(starfield::StarfieldSettings const& settings) {
    starfield_component_->apply_settings(settings, colours);
}

} // namespace ioj
