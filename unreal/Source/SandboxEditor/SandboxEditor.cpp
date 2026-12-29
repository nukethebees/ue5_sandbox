#include "SandboxEditor/SandboxEditor.h"

#include "SandboxEditor/EntityGeometryExport.h"
#include <ioj/paths.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCore/PathConversion.h>

#include "Containers/UnrealString.h"
#include "Framework/Commands/UIAction.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/Internationalization.h"
#include "Logging/LogMacros.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"

#include <expected>

#define LOCTEXT_NAMESPACE "FSandboxEditorModule"

DEFINE_LOG_CATEGORY_STATIC(LogEntityGeometryExport, Log, All);

namespace ioj::editor {
static auto export_shared_entity_geometry() -> std::expected<void, FString> {
    auto const path{to_unreal_path(paths::entity_geometry(*level_scripts_directory()))};
    auto result{export_entity_geometry(path)};
    if (!result) {
        UE_LOG(LogEntityGeometryExport, Error, TEXT("Exporting %s: %s"), *path, *result.error());
        return result;
    }

    UE_LOG(LogEntityGeometryExport, Display, TEXT("Exported entity geometry to %s"), *path);
    return {};
}

static FAutoConsoleCommand export_geometry_command{
    TEXT("Sandbox.ExportEntityGeometry"),
    TEXT("Export shared entity geometry for native simulation."),
    FConsoleCommandDelegate::CreateLambda([] { export_shared_entity_geometry(); })};
} // namespace ioj::editor

void FSandboxEditorModule::StartupModule() {
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
        this, &FSandboxEditorModule::register_menu_extensions));
}

void FSandboxEditorModule::ShutdownModule() {
    UToolMenus::UnRegisterStartupCallback(this);
    UToolMenus::UnregisterOwner(this);
}

void FSandboxEditorModule::register_menu_extensions() {
    FToolMenuOwnerScoped owner{this};
    auto* const tool_menus{UToolMenus::Get()};
    if (!tool_menus) {
        return;
    }

    auto& resource_tools{tool_menus->ExtendMenu("LevelEditor.MainMenu.Tools")
                             ->FindOrAddSection("SandboxTools", LOCTEXT("Tools", "Space Game"))};
    resource_tools.AddMenuEntry(
        "ExportEntityGeometry",
        LOCTEXT("Geometry", "Export Entity Geometry"),
        LOCTEXT("GeometryTip", "Export shared mesh bounds and attachment points."),
        FSlateIcon{},
        FUIAction{FExecuteAction::CreateLambda([] {
            auto const result{ioj::editor::export_shared_entity_geometry()};
            FMessageDialog::Open(EAppMsgType::Ok,
                                 result ? LOCTEXT("SavedGeometry", "Saved shared entity geometry.")
                                        : FText::FromString(result.error()));
        })});
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FSandboxEditorModule, SandboxEditor)
