#pragma once

#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/presentation/widgets/SimulationHudWidget.h>

#include "BattleViewerHudWidget.generated.h"

class UTextBlock;
namespace ioj {
class UForceStatusWidget;
class UValueWidget;

UCLASS()
class SPACEGAMEPRESENTATION_API UBattleViewerHudWidget : public USimulationHudWidget {
    GENERATED_BODY()
  public:
    void apply_ui_style(FGameUiStyle const& style) override;
    void set_movement_speed(float speed);
    void set_entity_counts(sim::EntityCounts const& counts);
    void set_entity_colours(TeamArray<FLinearColor> const& colours);
  protected:
    void NativeOnInitialized() override;

    UPROPERTY(meta = (BindWidget))
    UForceStatusWidget* force_status_widget{nullptr};

    UPROPERTY(meta = (BindWidget))
    UTextBlock* controls_label{nullptr};

    UPROPERTY(meta = (BindWidget))
    UValueWidget* camera_speed_widget{nullptr};
};

} // namespace ioj
