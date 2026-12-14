#include "SbxUIExperiments/Radar3D/Radar3DShowcase.h"

#include "Benchmarks/Radar3D/Radar3DBenchmark.h"

#include "SandboxUI/Radar/RadarTypes.h"
#include "SandboxUI/Radar/SRadarWidget.h"
#include "SandboxUI/slate/SlateSlots.h"
#include "SandboxUI/widgets/SLabeledRow.h"

#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SExperimentPanel.h"

#include <utility>
namespace SlateGenerated {
struct URadar3DShowcaseBuilder {
    using ThisClass = ::URadar3DShowcase;

    explicit URadar3DShowcaseBuilder(ThisClass& self)
        : self_{self} {}

    auto BuildRadarWidget() { return SNew(SRadarWidget); }

    auto RebuildWidget(auto&& on_value_changed, auto&& radar_widget) {
        return SNew(SExperimentPanel)
            .Title(NSLOCTEXT("Radar3D", "Title", "RDG 3D Radar Experiment"))
            .Description(NSLOCTEXT("Radar3D",
                                   "Description",
                                   "Synthetic CPU contacts are rendered by RDG into one offscreen "
                                   "texture and displayed by Slate."))
            .Controls()
                [SNew(SVerticalBox) +
                 SandboxUI::Slate::vbox_auto_slot(FMargin{0.0f, 0.0f, 0.0f, 10.0f})
                     [SNew(SLabeledRow)
                          .Label(NSLOCTEXT("Radar3D", "ContactCount", "Contacts"))
                          .ContentHAlign(HAlign_Left)
                              [SNew(SSpinBox<int32>)
                                   .MinValue(1.0)
                                   .MaxValue(512.0)
                                   .MinSliderValue(1.0)
                                   .MaxSliderValue(512.0)
                                   .Delta(1.0)
                                   .MinDesiredWidth(120.0f)
                                   .Value(5.0)
                                   .OnValueChanged_Lambda(std::forward<decltype(on_value_changed)>(
                                       on_value_changed))]] +
                 SandboxUI::Slate::vbox_auto_slot()
                     [SNew(SExperimentBenchmark)
                          .ButtonText(
                              NSLOCTEXT("Radar3D", "RunBenchmark", "Benchmark RDG contact scaling"))
                          .ToolTipText(NSLOCTEXT(
                              "Radar3D",
                              "RunBenchmarkTooltip",
                              "Runs a short 512x512 benchmark at 32, 128, 256, and 512 contacts."))
                          .OnClicked_UObject(&self_, &ThisClass::run_benchmark)
                          .Output()[SAssignNew(self_.benchmark_output_, SMultiLineEditableTextBox)
                                        .IsReadOnly(true)
                                        .Text(NSLOCTEXT("Radar3D",
                                                        "BenchmarkInstructions",
                                                        "Results appear here. The CLI writes the "
                                                        "same stages to CSV."))]]]
            .Preview()[SNew(SBox).WidthOverride(512.0f).HeightOverride(
                512.0f)[std::forward<decltype(radar_widget)>(radar_widget)]];
    }

  private:
    ThisClass& self_;
};
} // namespace SlateGenerated

URadar3DShowcase::URadar3DShowcase() {
    TabDisplayName = NSLOCTEXT("Radar3D", "ShowcaseTabName", "RDG 3D Radar Experiment");
    bAlwaysReregisterWithWindowsMenu = true;
}

TSharedRef<SWidget> URadar3DShowcase::RebuildWidget() {
    auto builder{SlateGenerated::URadar3DShowcaseBuilder{*this}};
    radar_widget_ = builder.BuildRadarWidget();
    radar_frame_store_ = MakeShared<FRadarFrameStore, ESPMode::ThreadSafe>();
    radar_widget_->set_frame_store(radar_frame_store_);
    populate_frame(19);
    radar_widget_->render();
    auto on_value_changed{[this](int32 const contact_count) { set_contact_count(contact_count); }};

    return builder.RebuildWidget(std::move(on_value_changed), radar_widget_.ToSharedRef());
}

void URadar3DShowcase::set_contact_count(int32 const contact_count) {
    populate_frame(FMath::Max(contact_count, 1));
    radar_widget_->render();
}

void URadar3DShowcase::populate_frame(int32 const contact_count) {
    auto& frame{radar_frame_store_->next()};
    frame.combat_display_radius = 0.45f;
    frame.tactical_display_radius = 0.8f;
    auto& instances{frame.instances};
    instances.clear();
    instances.reserve(contact_count);
    FLinearColor const colors[]{
        {0.12f, 0.72f, 1.0f, 1.0f},
        {1.0f, 0.08f, 0.035f, 1.0f},
        {0.78f, 0.84f, 0.86f, 1.0f},
    };

    auto const non_player_count{FMath::Max(contact_count - 1, 0)};
    for (bool const selected_pass : {false, true}) {
        for (int32 index{0}; index < non_player_count; ++index) {
            auto const flag_variant{index % 9};
            auto const selected{flag_variant == 0 || flag_variant == 3};
            auto const flags{selected ? ioj::ui::radar::ContactFlags::Selected
                                      : ioj::ui::radar::ContactFlags::None};
            if (selected != selected_pass) {
                continue;
            }
            auto const angle{static_cast<float>(index) * 2.399963f};
            FVector2f const direction{FMath::Cos(angle), FMath::Sin(angle)};
            auto const hex_denominator{
                FMath::Max(FMath::Abs(direction.X) * 0.8660254f + FMath::Abs(direction.Y) * 0.5f,
                           FMath::Abs(direction.Y))};
            auto const boundary_radius{0.8660254f / hex_denominator};
            auto const zone_fraction{FMath::Fmod(index * 0.618034f, 1.0f)};
            auto const radius_fraction{index % 3 == 0   ? 0.12f + 0.28f * zone_fraction
                                       : index % 3 == 1 ? 0.50f + 0.22f * zone_fraction
                                                        : 0.83f + 0.13f * zone_fraction};
            auto radar_position{FVector3f{direction.X * radius_fraction * boundary_radius,
                                          direction.Y * radius_fraction * boundary_radius,
                                          -0.72f + 0.72f * static_cast<float>(index % 3)}};
            if (index >= 12 && index < 15) {
                radar_position = {0.22f + 0.015f * static_cast<float>(index - 12),
                                  -0.12f,
                                  -0.35f + 0.35f * static_cast<float>(index - 12)};
            }
            auto const glyph{static_cast<ioj::ui::radar::Glyph>(1 + index % 6)};
            auto const heading{glyph == ioj::ui::radar::Glyph::Fighter ? angle + UE_HALF_PI : 0.0f};
            instances.push_back({
                .radar_position = ioj::Vector3f{radar_position},
                .size_scale = 1.0f,
                .packed_color = pack_radar_color(colors[index % UE_ARRAY_COUNT(colors)]),
                .packed_glyph_and_flags = ioj::ui::radar::pack_display(glyph, flags, heading),
            });
        }
    }
    instances.push_back({
        .radar_position = {},
        .size_scale = 1.0f,
        .packed_color = pack_radar_color({1.0f, 0.72f, 0.18f, 1.0f}),
        .packed_glyph_and_flags = ioj::ui::radar::pack_display(ioj::ui::radar::Glyph::Player,
                                                               ioj::ui::radar::ContactFlags::None),
    });
    radar_frame_store_->publish();
}

auto URadar3DShowcase::run_benchmark() -> FReply {
    FRadar3DBenchmarkOptions options;
    options.warmup_iterations = 2;
    options.measured_iterations = 10;
    auto const report{run_radar_3d_benchmark(options)};
    benchmark_output_->SetText(FText::FromString(report.to_text()));
    return FReply::Handled();
}
