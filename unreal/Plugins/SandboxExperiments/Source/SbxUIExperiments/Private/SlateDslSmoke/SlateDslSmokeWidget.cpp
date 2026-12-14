#include "SbxUIExperiments/SlateDslSmoke/SlateDslSmokeWidget.h"

#include "SandboxUI/slate/SlateSlots.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include <utility>
namespace SlateGenerated {
struct USlateDslSmokeWidgetBuilder {
    using ThisClass = ::USlateDslSmokeWidget;

    explicit USlateDslSmokeWidgetBuilder(ThisClass& self)
        : self_{self} {}

    auto RebuildWidget(auto&& on_value_changed) {
        return SNew(SVerticalBox) +
               SandboxUI::Slate::vbox_auto_slot(FMargin{
                   8.0f, 8.0f, 8.0f, 4.0f})[SNew(STextBlock)
                                                .Text(FText::FromString(TEXT(
                                                    "This widget was generated from Slate DSL")))] +
               SandboxUI::Slate::vbox_auto_slot(FMargin{
                   8.0f, 4.0f})[SNew(SSpinBox<int32>)
                                    .MinValue(0.0)
                                    .MaxValue(100.0)
                                    .Value(5.0)
                                    .OnValueChanged_Lambda(std::forward<decltype(on_value_changed)>(
                                        on_value_changed))] +
               SandboxUI::Slate::vbox_auto_slot(FMargin{
                   8.0f,
                   4.0f,
                   8.0f,
                   8.0f})[SNew(SButton)
                              .Text(FText::FromString(TEXT("Invoke private UObject callback")))
                              .OnClicked_UObject(&self_, &ThisClass::handle_clicked)];
    }

  private:
    ThisClass& self_;
};
} // namespace SlateGenerated

DEFINE_LOG_CATEGORY_STATIC(LogSlateDslSmokeWidget, Log, All);

USlateDslSmokeWidget::USlateDslSmokeWidget() {
    TabDisplayName = NSLOCTEXT("SlateDslSmoke", "TabName", "Slate DSL Smoke Widget");
    bAlwaysReregisterWithWindowsMenu = true;
}

TSharedRef<SWidget> USlateDslSmokeWidget::RebuildWidget() {
    auto on_value_changed{[this](int32 const value) {
        selected_value_ = value;
        UE_LOG(LogSlateDslSmokeWidget, Display, TEXT("Generated slider value: %d"), value);
    }};

    return SlateGenerated::USlateDslSmokeWidgetBuilder{*this}.RebuildWidget(
        std::move(on_value_changed));
}

auto USlateDslSmokeWidget::handle_clicked() -> FReply {
    ++click_count_;
    UE_LOG(LogSlateDslSmokeWidget,
           Display,
           TEXT("Generated button clicked %d time(s); selected value is %d"),
           click_count_,
           selected_value_);
    return FReply::Handled();
}
