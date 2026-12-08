#pragma once

#include "ioj/sim/entities/team_entity_array.h"
#include "SpaceGamePresentation/entities/TeamColours.h"

#include <SandboxUI/EntityOverlay/EntityOverlayFrameStore.h>
#include <SandboxUI/EntityOverlay/EntityOverlayTypes.h>

#include <Blueprint/UserWidget.h>
#include <CoreMinimal.h>

#include "SimulationHudWidget.generated.h"

class SEntityOverlayWidget;

namespace ioj {
class UForceStatusWidget;
class FGameUiStyle;

UCLASS(Abstract)
class SPACEGAMEPRESENTATION_API USimulationHudWidget : public UUserWidget {
    GENERATED_BODY()
  public:
    virtual void apply_ui_style(FGameUiStyle const& style);
    void set_entity_counts(sim::EntityCounts const& counts);
    void set_entity_colours(FTeamColours const& colours);
    void set_entity_overlay_frame_store(FEntityOverlayFrameStoreConstPtr frame_store);
    void set_entity_overlay_style(FEntityOverlayStyle const& style);
    auto try_get_entity_overlay_view(FEntityOverlayView& view) const -> bool;

  protected:
    auto RebuildWidget() -> TSharedRef<SWidget> override;
    void ReleaseSlateResources(bool release_children) override;
    void NativeTick(FGeometry const& geometry, float delta_time) override;

    UPROPERTY(meta = (BindWidget))
    UForceStatusWidget* force_status_widget{nullptr};

  private:
    FEntityOverlayFrameStoreConstPtr entity_overlay_frame_store_;
    FEntityOverlayStyle entity_overlay_style_;
    TSharedPtr<SEntityOverlayWidget> entity_overlay_widget_;
};

} // namespace ioj
