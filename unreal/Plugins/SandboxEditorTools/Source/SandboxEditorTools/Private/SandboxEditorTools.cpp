// Copyright Epic Games, Inc. All Rights Reserved.

#include "SandboxEditorTools.h"

#include "Bool3.h"
#include "SandboxEditorToolsSubsystem.h"

#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include <Editor.h>
#include <Selection.h>
#include <SlateIM.h>
#include <SlateIMWidgetBase.h>

class FSandboxToolsPanel final : public FSlateIMExposedBase {
  public:
    FSandboxToolsPanel()
        : FSlateIMExposedBase(TEXT("SandboxTools")) {}
    void DrawContent(float) override {
        auto* tools{GEditor->GetEditorSubsystem<USandboxEditorToolsSubsystem>()};
        SlateIM::Text(tools->get_cursor_name());
        if (SlateIM::Button(TEXT("Spawn"))) {
            tools->get_cursor();
        }
        if (SlateIM::Button(TEXT("Destroy"))) {
            tools->destroy_cursor();
        }
        if (SlateIM::Button(TEXT("Move to actor"))) {
            auto* selected{GEditor->GetSelectedActors()};
            if (selected && selected->Num()) {
                tools->move_cursor_to_actor(Cast<AActor>(selected->GetSelectedObject(0)));
            }
        }
        SlateIM::CheckBox(TEXT("Roll"), axes_.roll);
        SlateIM::CheckBox(TEXT("Pitch"), axes_.pitch);
        SlateIM::CheckBox(TEXT("Yaw"), axes_.yaw);
        if (SlateIM::Button(TEXT("Look at cursor"))) {
            tools->align_actors_to_cursor(axes_);
        }
        if (SlateIM::Button(TEXT("Look away from cursor"))) {
            tools->align_actors_away_from_cursor(axes_);
        }
        SlateIM::Text(TEXT("Layout offset X, Y, Z"));
        SlateIM::SpinBox(offset_.X, {}, {});
        SlateIM::SpinBox(offset_.Y, {}, {});
        SlateIM::SpinBox(offset_.Z, {}, {});
        if (SlateIM::Button(TEXT("Align (Cube)"))) {
            tools->position_actors({.shape = EGridLayoutShape::Cuboid,
                                    .offset_mode = ELayoutOffsetMode::CentreToCentre,
                                    .offset = offset_});
        }
    }
  private:
    FRotationBool axes_{false, true, false};
    FVector offset_{};
};

#define LOCTEXT_NAMESPACE "FSandboxEditorToolsModule"

void FSandboxEditorToolsModule::StartupModule() {
    auto& menu_entry{
        FGlobalTabmanager::Get()
            ->RegisterNomadTabSpawner(
                tab_name,
                FOnSpawnTab::CreateRaw(this, &FSandboxEditorToolsModule::SpawnMainPanelTab))
            .SetDisplayName(LOCTEXT("SandboxEditorToolsTab", "Sandbox Tools"))
            .SetMenuType(ETabSpawnerMenuType::Enabled)};
    menu_entry.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());
}

void FSandboxEditorToolsModule::ShutdownModule() {
    FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(tab_name);
}

auto FSandboxEditorToolsModule::SpawnMainPanelTab(FSpawnTabArgs const&) -> TSharedRef<SDockTab> {
    if (!main_panel.IsValid()) {
        main_panel = MakeShared<FSandboxToolsPanel>();
        main_panel->EnableWidget();
    }

    auto const tab{SNew(SDockTab).TabRole(ETabRole::NomadTab)};
    tab->SetContent(main_panel->GetExposedWidget());

    return tab;
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FSandboxEditorToolsModule, SandboxEditorTools)
