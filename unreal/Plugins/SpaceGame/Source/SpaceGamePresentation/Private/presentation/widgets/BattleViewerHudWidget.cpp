#include <SpaceGamePresentation/presentation/widgets/BattleViewerHudWidget.h>

#include <SandboxGameShared/ui/widgets/ValueWidget.h>
#include <SpaceGamePresentation/presentation/widgets/ForceStatusWidget.h>
#include <SpaceGamePresentation/ui/style/GameUiStyle.h>

#include <Components/TextBlock.h>

namespace ioj {
void UBattleViewerHudWidget::NativeOnInitialized() {
    Super::NativeOnInitialized();
    if (IsValid(controls_label)) {
        controls_label->SetText(INVTEXT(
            "WASD move  //  Q/E vertical  //  RMB toggle look  //  wheel speed  //  Shift boost"));
    }
    if (IsValid(camera_speed_widget)) {
        camera_speed_widget->set_format_spec(TEXT("CAMERA SPEED // {0}"));
    }
}

void UBattleViewerHudWidget::apply_ui_style(FGameUiStyle const& style) {
    Super::apply_ui_style(style);
    auto const& hud_style{style.hud()};
    if (IsValid(force_status_widget)) {
        force_status_widget->apply_hud_style(hud_style);
    }
    if (IsValid(controls_label)) {
        apply_text_style(*controls_label, hud_style.caption_text);
    }
    if (IsValid(camera_speed_widget)) {
        camera_speed_widget->set_text_style(hud_style.secondary_text);
    }
}

void UBattleViewerHudWidget::set_movement_speed(float const speed) {
    if (IsValid(camera_speed_widget)) {
        camera_speed_widget->update(FMath::RoundToInt(speed));
    }
}

void UBattleViewerHudWidget::set_entity_counts(sim::EntityCounts const& counts) {
    if (IsValid(force_status_widget)) {
        force_status_widget->set_entity_counts(counts);
    }
}

void UBattleViewerHudWidget::set_entity_colours(TeamArray<FLinearColor> const& colours) {
    if (IsValid(force_status_widget)) {
        force_status_widget->set_team_colours(colours);
    }
}

} // namespace ioj
