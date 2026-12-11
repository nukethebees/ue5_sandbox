#include "SandboxEditor/SandboxEditor.h"

#include <Editor.h>
#include <EditorViewportCommands.h>
#include <Elements/Framework/TypedElementSelectionSet.h>
#include <Engine/Selection.h>
#include <EngineDefines.h>
#include <Framework/Application/IInputProcessor.h>
#include <Framework/Application/SlateApplication.h>
#include <Framework/Commands/UICommandInfo.h>
#include <GameFramework/Actor.h>
#include <HAL/PlatformTime.h>
#include <ILevelEditor.h>
#include <Input/Events.h>
#include <LevelEditor.h>
#include <LevelEditorViewport.h>
#include <Misc/ConfigCacheIni.h>
#include <SLevelViewport.h>
#include <Widgets/SViewport.h>

namespace ioj::editor {
static bool frame_perspective_placement(FLevelEditorViewportClient& client) {
    if (!client.IsPerspective() || client.IsAnyActorLocked()) {
        return false;
    }

    auto const* selection{GEditor->GetSelectedActors()->GetElementSelectionSet()};
    FBoxSphereBounds bounds{ForceInit};
    if (!selection ||
        !client.GetFocusBounds(selection->GetNormalizedElementList(selection->GetElementList(), {}),
                               bounds)) {
        return false;
    }

    // Resolve the first tap's destination, even if its focus animation is still running.
    client.FocusViewportOnBox(bounds.GetBox(), true);
    auto const centre{client.GetLookAtLocation()};
    client.SetViewLocation(centre + 2.0 * (client.GetViewLocation() - centre));
    client.Invalidate();
    return true;
}

static bool frame_placement(TArray<TSharedPtr<SLevelViewport>> const& panes,
                            SLevelViewport& active) {
    FBox pivots{ForceInit};
    for (auto it{GEditor->GetSelectedActorIterator()}; it; ++it) {
        auto* actor{CastChecked<AActor>(*it)};
        pivots += actor->GetActorTransform().TransformPosition(actor->GetPivotOffset());
    }
    if (!pivots.IsValid) {
        return false;
    }

    auto& active_client{active.GetLevelViewportClient()};
    bool const framed_perspective{frame_perspective_placement(active_client)};
    TArray<FLevelEditorViewportClient*, TInlineAllocator<4>> targets;
    for (auto const& pane : panes) {
        auto& client{pane->GetLevelViewportClient()};
        if (client.IsOrtho() && client.IsVisible() && client.Viewport &&
            client.Viewport->GetSizeXY().GetMin() > 0) {
            targets.Add(&client);
        }
    }
    if (targets.IsEmpty()) {
        return framed_perspective;
    }

    auto& reference{targets.Contains(&active_client) ? active_client : *targets[0]};
    double width_km{5.0};
    GConfig->GetDouble(
        TEXT("SandboxEditor.ActorPlacement"), TEXT("FocusWidthKm"), width_km, GEditorIni);
    if (!FMath::IsFinite(width_km) || width_km <= 0.) {
        return framed_perspective;
    }
    double const current_width_cm{reference.GetOrthoUnitsPerPixel(reference.Viewport) *
                                  static_cast<double>(reference.Viewport->GetSizeXY().X)};
    auto const zoom{
        FMath::Clamp(reference.GetOrthoZoom() * (width_km * 100000.0 / current_width_cm),
                     MIN_ORTHOZOOM,
                     MAX_ORTHOZOOM)};
    for (auto* client : targets) {
        client->FocusViewportOnBox(pivots, true);
        client->SetOrthoZoom(static_cast<float>(zoom));
        client->Invalidate();
    }
    return true;
}

class PlacementFocus final : public IInputProcessor {
  public:
    void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

    bool HandleKeyDownEvent(FSlateApplication& slate, FKeyEvent const& key) override {
        if (key.IsRepeat()) {
            return false;
        }
        if (key.GetKey() != EKeys::F || key.GetModifierKeys().AnyModifiersDown() ||
            !slate.GetPressedMouseButtons().IsEmpty() || !GEditor || GEditor->PlayWorld ||
            !FEditorViewportCommands::IsRegistered() ||
            !FEditorViewportCommands::Get().FocusViewportToSelection->HasActiveChord(
                FInputChord{EKeys::F})) {
            first_pane_.Reset();
            return false;
        }

        auto* module{FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor"))};
        auto const editor{module ? module->GetFirstLevelEditor() : nullptr};
        if (editor) {
            auto const focused{slate.GetKeyboardFocusedWidget()};
            for (auto const& tab : editor->GetViewportsByTab()) {
                for (auto const& pane : tab.Value) {
                    if (!focused || pane->GetViewportWidget().Pin() != focused) {
                        continue;
                    }
                    auto const now{FPlatformTime::Seconds()};
                    if (released_ && first_pane_.Pin() == pane && now - first_press_ <= 0.35) {
                        first_pane_.Reset();
                        return frame_placement(tab.Value, *pane);
                    }
                    first_pane_ = pane;
                    first_press_ = now;
                    released_ = false;
                    return false;
                }
            }
        }
        first_pane_.Reset();
        return false;
    }

    bool HandleKeyUpEvent(FSlateApplication&, FKeyEvent const& key) override {
        if (key.GetKey() == EKeys::F) {
            released_ = true;
        }
        return false;
    }

  private:
    TWeakPtr<SLevelViewport> first_pane_;
    double first_press_{};
    bool released_{};
};
}

void FSandboxEditorModule::register_placement_focus() {
    if (!placement_focus_ && FSlateApplication::IsInitialized() && !IsRunningCommandlet()) {
        placement_focus_ = MakeShared<ioj::editor::PlacementFocus>();
        FSlateApplication::Get().RegisterInputPreProcessor(placement_focus_);
    }
}

void FSandboxEditorModule::unregister_placement_focus() {
    if (placement_focus_ && FSlateApplication::IsInitialized()) {
        FSlateApplication::Get().UnregisterInputPreProcessor(placement_focus_);
    }
    placement_focus_.Reset();
}
