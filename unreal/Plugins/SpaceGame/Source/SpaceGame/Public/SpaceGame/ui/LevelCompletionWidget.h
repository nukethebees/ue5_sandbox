#pragma once

#include "SpaceGame/ui/common/MenuActivatableWidget.h"
#include "SpaceGamePresentation/ui/style/GameUiStyle.h"
#include <SpaceGame/levels/LevelCompletion.h>

#include "LevelCompletionWidget.generated.h"

class UNativeWidgetHost;

namespace ioj {
class SLevelCompletionView;
class UGameUiStyleSubsystem;

UCLASS()
class SPACEGAME_API ULevelCompletionWidget : public UMenuActivatableWidget {
    GENERATED_BODY()
  public:
    ULevelCompletionWidget();

    void prepare_for_open(FLevelCompletion completion);
    void request_return_to_level_select();
    auto completion() const -> FLevelCompletion const& { return completion_; }


  protected:
    void NativeOnInitialized() override;
    auto focus_target() const -> UWidget* override;
    auto NativeOnFocusReceived(FGeometry const& geometry, FFocusEvent const& focus_event)
        -> FReply override;
    void ReleaseSlateResources(bool release_children) override;

    UPROPERTY(meta = (BindWidget))
    UNativeWidgetHost* view_host{nullptr};
  private:
    void refresh_view();

    FLevelCompletion completion_;
    TSharedPtr<SLevelCompletionView> view_{};
    FGameUiStyle fallback_style_{};
    UPROPERTY(Transient)
    UGameUiStyleSubsystem* style_{nullptr};
};
}
