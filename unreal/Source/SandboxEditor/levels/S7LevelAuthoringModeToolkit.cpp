#include "SandboxEditor/levels/S7LevelAuthoringModeToolkit.h"

#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"
#include "SandboxEditor/levels/S7LevelAuthoringMode.h"
#include <SpaceGamePresentation/entities/TestTeamConversion.h>

#include <Async/Async.h>
#include <IDetailsView.h>
#include <SlateIM.h>
#include <Widgets/Input/SEditableTextBox.h>
#include <Widgets/Layout/SBox.h>

#define LOCTEXT_NAMESPACE "FS7LevelAuthoringModeToolkit"

FS7LevelAuthoringModeToolkit::FS7LevelAuthoringModeToolkit()
    : FSlateIMExposedBase(TEXT("SpaceGameLevelAuthoringPanel")) {}

void FS7LevelAuthoringModeToolkit::Init(TSharedPtr<IToolkitHost> const& toolkit_host,
                                        TWeakObjectPtr<UEdMode> const owning_mode) {
    FModeToolkit::Init(toolkit_host, owning_mode);
    mode_ = Cast<US7LevelAuthoringMode>(owning_mode.Get());

    SAssignNew(entity_id_, SEditableTextBox)
        .OnTextCommitted(this, &FS7LevelAuthoringModeToolkit::commit_script_id);
    SAssignNew(content_, SBox);
    OnExposedWidgetChanged.AddLambda(
        [this](TSharedRef<SWidget> widget) { content_->SetContent(widget); });
    EnableWidget();
}

auto FS7LevelAuthoringModeToolkit::GetToolkitFName() const -> FName {
    return TEXT("SpaceGameLevelAuthoring");
}

auto FS7LevelAuthoringModeToolkit::GetBaseToolkitName() const -> FText {
    return LOCTEXT("ToolkitName", "Space Game Level Authoring");
}

auto FS7LevelAuthoringModeToolkit::GetInlineContent() const -> TSharedPtr<SWidget> {
    return content_;
}

void FS7LevelAuthoringModeToolkit::DrawContent(float) {
    auto* const mode{mode_.Get()};
    if (!mode) {
        return;
    }
    auto* const document{mode->document()};
    auto const new_document{displayed_document_.Get() != document || displayed_document_.IsStale()};
    if (new_document) {
        displayed_document_ = document;
        SetModeSettingsObject(document);
    }
    auto const id{mode->selected_script_id()};
    if (new_document || displayed_id_ != id) {
        displayed_id_ = id;
        entity_id_->SetText(FText::FromString(id));
    }

    SlateIM::BeginScrollBox(Orient_Vertical);
    auto const action = [weak_mode = mode_](FStringView label,
                                            void (US7LevelAuthoringMode::*method)()) {
        if (SlateIM::Button(label)) {
            // Modal editor commands may tick Slate. Finish drawing the panel first.
            AsyncTask(ENamedThreads::GameThread, [weak_mode, method] {
                if (auto* const active_mode{weak_mode.Get()}) {
                    (active_mode->*method)();
                }
            });
        }
    };
    action(TEXT("Check scene"), &US7LevelAuthoringMode::check_scene);
    action(TEXT("Export scene"),
           static_cast<void (US7LevelAuthoringMode::*)()>(&US7LevelAuthoringMode::export_scene));
    action(TEXT("Force export scene"), &US7LevelAuthoringMode::force_export_scene);
    action(TEXT("Create level script"), &US7LevelAuthoringMode::create_document);
    action(TEXT("Link existing script"), &US7LevelAuthoringMode::link_script);
    action(TEXT("Rebuild scene from script"), &US7LevelAuthoringMode::rebuild_scene);
    action(TEXT("Discard edits and rebuild"), &US7LevelAuthoringMode::force_rebuild_scene);
    action(TEXT("Open level script"), &US7LevelAuthoringMode::open_script_editor);
    action(TEXT("Unlink script"), &US7LevelAuthoringMode::unlink_script);

    auto visibility{mode->collision_overlays()};
    bool const grid_changed{SlateIM::CheckBox(TEXT("Show collision grid"), visibility.grid)};
    bool const bounds_changed{SlateIM::CheckBox(TEXT("Show collision bounds"), visibility.bounds)};
    bool const world_bounds_changed{
        SlateIM::CheckBox(TEXT("Show world bounds"), visibility.world_bounds)};
    if (grid_changed || bounds_changed || world_bounds_changed) {
        mode->set_collision_overlays(visibility);
    }

    if (mode->has_selected_proxy()) {
        SlateIM::Text(TEXT("Set selected team"));
        for (auto const team : ioj::EnumTraits<ioj::Team>::values) {
            auto const value{ioj::to_unreal(team)};
            if (SlateIM::Button(StaticEnum<ioj::ETestTeam>()->GetNameStringByValue(
                    static_cast<int64>(value)))) {
                mode->set_selected_team(value);
            }
        }
    }
    if (!id.IsEmpty()) {
        SlateIM::Text(TEXT("Script ID (Enter to rename)"));
        SlateIM::Widget(entity_id_.ToSharedRef());
    }
    SlateIM::Widget(ModeDetailsView.ToSharedRef());
    SlateIM::EndScrollBox();
}

void FS7LevelAuthoringModeToolkit::commit_script_id(FText const& text, ETextCommit::Type commit) {
    if (auto* const mode{mode_.Get()}) {
        if (commit == ETextCommit::OnEnter && displayed_document_.Get() == mode->document() &&
            displayed_id_ == mode->selected_script_id()) {
            mode->rename_selected_entity(text.ToString());
        }
        displayed_id_ = mode->selected_script_id();
        entity_id_->SetText(FText::FromString(displayed_id_));
    }
}

#undef LOCTEXT_NAMESPACE
