#include "SbxUIExperiments/VolumeHeatmap3D/VolumeHeatmap3DShowcase.h"

#include "Benchmarks/VolumeHeatmap3D/VolumeHeatmap3DBenchmark.h"
#include "SVolumeHeatmap3DWidget.h"

#include "SandboxUI/slate/SlateSlots.h"
#include "SandboxUI/widgets/SLabeledRow.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SExperimentPanel.h"

#include <utility>
namespace SlateGenerated {
struct UVolumeHeatmap3DShowcaseBuilder {
    using ThisClass = ::UVolumeHeatmap3DShowcase;

    explicit UVolumeHeatmap3DShowcaseBuilder(ThisClass& self)
        : self_{self} {}

    auto BuildVolumeWidget() { return SNew(SVolumeHeatmap3DWidget); }

    auto BuildGridButton(auto&& label, auto&& on_clicked) {
        return SNew(SButton).Text(label).OnClicked_Lambda(
            std::forward<decltype(on_clicked)>(on_clicked));
    }

    auto RebuildWidget(auto&& show_clouds,
                       auto&& show_shell,
                       auto&& grid_button,
                       auto&& set_slice_count,
                       auto&& set_density_scale,
                       auto&& set_yaw,
                       auto&& set_pitch,
                       auto&& volume_widget) {
        auto const label_min_width{56.0f};
        auto const control_padding{FMargin{0.0f, 0.0f, 0.0f, 5.0f}};
        auto const pattern_button_padding{FMargin{0.0f, 0.0f, 6.0f, 0.0f}};
        auto const grid_button_padding{FMargin{0.0f, 0.0f, 3.0f, 0.0f}};
        auto const paired_control_padding{FMargin{14.0f, 0.0f, 0.0f, 0.0f}};
        auto const rotation_padding{FMargin{0.0f, 0.0f, 0.0f, 8.0f}};
        auto const control_width{100.0};
        auto const rotation_control_width{90.0};
        auto const preview_size{512.0f};

        return SNew(SExperimentPanel)
            .Title(NSLOCTEXT("VolumeHeatmap3D", "Title", "RDG 3D Volume Heatmap"))
            .Description(NSLOCTEXT("VolumeHeatmap3D",
                                   "Description",
                                   "A dense CPU volume is uploaded on change and composited as one "
                                   "instanced, view-aligned slice draw."))
            .Controls()
                [SNew(SVerticalBox) +
                 SandboxUI::Slate::vbox_auto_slot(FMargin{control_padding})
                     [SNew(SHorizontalBox) +
                      SandboxUI::Slate::hbox_auto_slot(FMargin{pattern_button_padding})
                          [SNew(SButton)
                               .Text(NSLOCTEXT("VolumeHeatmap3D", "Clouds", "Gaussian clouds"))
                               .OnClicked_Lambda(
                                   std::forward<decltype(show_clouds)>(show_clouds))] +
                      SandboxUI::Slate::hbox_auto_slot()
                          [SNew(SButton)
                               .Text(NSLOCTEXT("VolumeHeatmap3D", "Shell", "Hollow shell"))
                               .OnClicked_Lambda(std::forward<decltype(show_shell)>(show_shell))]] +
                 SandboxUI::Slate::vbox_auto_slot(FMargin{control_padding})
                     [SNew(SLabeledRow)
                          .Label(NSLOCTEXT("VolumeHeatmap3D", "Grid", "Grid"))
                          .LabelMinWidth(label_min_width)
                              [SNew(SHorizontalBox) +
                               SandboxUI::Slate::hbox_auto_slot(
                                   FMargin{grid_button_padding})[grid_button(16.0)] +
                               SandboxUI::Slate::hbox_auto_slot(
                                   FMargin{grid_button_padding})[grid_button(32.0)] +
                               SandboxUI::Slate::hbox_auto_slot(
                                   FMargin{grid_button_padding})[grid_button(64.0)] +
                               SandboxUI::Slate::hbox_auto_slot()[grid_button(128.0)]]] +
                 SandboxUI::Slate::vbox_auto_slot(FMargin{control_padding})
                     [SNew(SHorizontalBox) +
                      SandboxUI::Slate::hbox_auto_slot()
                          [SNew(SLabeledRow)
                               .Label(NSLOCTEXT("VolumeHeatmap3D", "Slices", "Slices"))
                               .LabelMinWidth(label_min_width)
                               .ContentHAlign(
                                   HAlign_Left)[SNew(SSpinBox<int32>)
                                                    .MinValue(8.0)
                                                    .MaxValue(256.0)
                                                    .MinSliderValue(8.0)
                                                    .MaxSliderValue(256.0)
                                                    .Delta(8.0)
                                                    .MinDesiredWidth(control_width)
                                                    .Value(96.0)
                                                    .OnValueCommitted_Lambda(
                                                        std::forward<decltype(set_slice_count)>(
                                                            set_slice_count))]] +
                      SandboxUI::Slate::hbox_auto_slot(FMargin{paired_control_padding})
                          [SNew(SLabeledRow)
                               .Label(NSLOCTEXT("VolumeHeatmap3D", "Density", "Density"))
                               .LabelMinWidth(label_min_width)
                               .ContentHAlign(
                                   HAlign_Left)[SNew(SSpinBox<float>)
                                                    .MinValue(0.25f)
                                                    .MaxValue(8.0f)
                                                    .MinSliderValue(0.25f)
                                                    .MaxSliderValue(8.0f)
                                                    .Delta(0.25f)
                                                    .MinDesiredWidth(control_width)
                                                    .Value(3.0f)
                                                    .OnValueCommitted_Lambda(
                                                        std::forward<decltype(set_density_scale)>(
                                                            set_density_scale))]]] +
                 SandboxUI::Slate::vbox_auto_slot(FMargin{rotation_padding})
                     [SNew(SHorizontalBox) +
                      SandboxUI::Slate::hbox_auto_slot()
                          [SNew(SLabeledRow)
                               .Label(NSLOCTEXT("VolumeHeatmap3D", "Yaw", "Yaw"))
                               .LabelMinWidth(label_min_width)
                               .ContentHAlign(HAlign_Left)
                                   [SNew(SSpinBox<float>)
                                        .MinValue(-180.0)
                                        .MaxValue(180.0)
                                        .MinSliderValue(-180.0)
                                        .MaxSliderValue(180.0)
                                        .Delta(1.0)
                                        .MinDesiredWidth(rotation_control_width)
                                        .Value(-51.0)
                                        .OnValueCommitted_Lambda(
                                            std::forward<decltype(set_yaw)>(set_yaw))]] +
                      SandboxUI::Slate::hbox_auto_slot(FMargin{paired_control_padding})
                          [SNew(SLabeledRow)
                               .Label(NSLOCTEXT("VolumeHeatmap3D", "Pitch", "Pitch"))
                               .LabelMinWidth(label_min_width)
                               .ContentHAlign(HAlign_Left)
                                   [SNew(SSpinBox<float>)
                                        .MinValue(-85.0)
                                        .MaxValue(85.0)
                                        .MinSliderValue(-85.0)
                                        .MaxSliderValue(85.0)
                                        .Delta(1.0)
                                        .MinDesiredWidth(rotation_control_width)
                                        .Value(29.0)
                                        .OnValueCommitted_Lambda(
                                            std::forward<decltype(set_pitch)>(set_pitch))]]] +
                 SandboxUI::Slate::vbox_auto_slot()
                     [SNew(SExperimentBenchmark)
                          .ButtonText(NSLOCTEXT("VolumeHeatmap3D",
                                                "RunBenchmark",
                                                "Benchmark grid and slice scaling"))
                          .OnClicked_UObject(&self_, &ThisClass::run_benchmark)
                          .OutputHeight(105.0f)
                          .Output()[SAssignNew(self_.benchmark_output_, SMultiLineEditableTextBox)
                                        .IsReadOnly(true)
                                        .Text(NSLOCTEXT("VolumeHeatmap3D",
                                                        "BenchmarkInstructions",
                                                        "Results appear here. The CLI writes the "
                                                        "same stages to CSV."))]]]
            .Preview()[SNew(SBox)
                           .WidthOverride(preview_size)
                           .HeightOverride(
                               preview_size)[std::forward<decltype(volume_widget)>(volume_widget)]];
    }

  private:
    ThisClass& self_;
};
} // namespace SlateGenerated

UVolumeHeatmap3DShowcase::UVolumeHeatmap3DShowcase() {
    TabDisplayName = NSLOCTEXT("VolumeHeatmap3D", "ShowcaseTabName", "RDG 3D Volume Heatmap");
    bAlwaysReregisterWithWindowsMenu = true;
}

TSharedRef<SWidget> UVolumeHeatmap3DShowcase::RebuildWidget() {
    auto builder{SlateGenerated::UVolumeHeatmap3DShowcaseBuilder{*this}};
    auto const volume_widget{builder.BuildVolumeWidget()};
    auto grid_button = [&builder, volume_widget](int32 const dimension) -> TSharedRef<SWidget> {
        auto on_clicked{[volume_widget, dimension] {
            volume_widget->set_grid_dimension(dimension);
            return FReply::Handled();
        }};
        return builder.BuildGridButton(FText::FromString(FString::Printf(TEXT("%d³"), dimension)),
                                       std::move(on_clicked));
    };
    auto show_clouds = [volume_widget] {
        volume_widget->set_pattern(EVolumeHeatmap3DPattern::GaussianClouds);
        return FReply::Handled();
    };
    auto show_shell = [volume_widget] {
        volume_widget->set_pattern(EVolumeHeatmap3DPattern::HollowShell);
        return FReply::Handled();
    };
    auto set_slice_count = [volume_widget](int32 const value, ETextCommit::Type) {
        volume_widget->set_slice_count(value);
    };
    auto set_density_scale = [volume_widget](float const value, ETextCommit::Type) {
        volume_widget->set_density_scale(value);
    };
    auto set_yaw = [volume_widget](float const value, ETextCommit::Type) {
        volume_widget->set_yaw(value);
    };
    auto set_pitch = [volume_widget](float const value, ETextCommit::Type) {
        volume_widget->set_pitch(value);
    };

    return builder.RebuildWidget(std::move(show_clouds),
                                 std::move(show_shell),
                                 grid_button,
                                 std::move(set_slice_count),
                                 std::move(set_density_scale),
                                 std::move(set_yaw),
                                 std::move(set_pitch),
                                 volume_widget);
}

auto UVolumeHeatmap3DShowcase::run_benchmark() -> FReply {
    FVolumeHeatmap3DBenchmarkOptions options;
    options.warmup_iterations = 2;
    options.measured_iterations = 10;
    auto const report{run_volume_heatmap_3d_benchmark(options)};
    benchmark_output_->SetText(FText::FromString(report.to_text()));
    return FReply::Handled();
}
