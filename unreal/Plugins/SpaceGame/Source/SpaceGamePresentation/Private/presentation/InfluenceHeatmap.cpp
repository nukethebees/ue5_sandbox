#include "SpaceGamePresentation/presentation/InfluenceHeatmap.h"

#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/sim/tasks/influence_cell.h>

#include <SandboxCoreEngine/strings.h>
#include <SandboxUI/widgets/SHeatmap2D.h>

#include <Brushes/SlateColorBrush.h>
#include <SlateIM.h>

#include <optional>

namespace ioj {
namespace influence_heatmap {
using Field = sim::tasks::InfluenceField;

struct FieldOption {
    TCHAR const* label;
    Field field;
};

inline constexpr FieldOption fields[]{
    {TEXT("Population"), Field::Population},
    {TEXT("Capital strength"), Field::CapitalStrength},
    {TEXT("Fighter strength"), Field::FighterStrength},
    {TEXT("Combat strength"), Field::CombatStrength},
    {TEXT("Desired fighter strength"), Field::DesiredFighterStrength},
    {TEXT("Protection deficit"), Field::ProtectionDeficit},
    {TEXT("Committed defence"), Field::CommittedDefence},
};

enum class Projection { Maximum, Sum, Slice };
}

void FInfluenceHeatmap::update_projection(presentation::InfluenceGridView const& grid) {
    using namespace influence_heatmap;
    FHeatmapGrid plane{grid.dimensions.x(), grid.dimensions.y()};
    auto const plane_size{plane.columns * plane.rows};
    auto const projection{static_cast<Projection>(projection_index_)};
    auto const first_z{projection == Projection::Slice ? slice_ : 0};
    auto const end_z{projection == Projection::Slice ? slice_ + 1 : grid.dimensions.z()};
    std::optional<Team> team;
    if (team_index_ > 0) {
        team = EnumTraits<Team>::values[team_index_ - 1];
    }
    auto const values{sim::tasks::influence_field_values(
        grid.values, grid.cell_count, fields[field_index_].field, team)};
    plane.values.Append(values.data() + static_cast<size_t>(first_z) * plane_size, plane_size);
    for (auto z{first_z + 1}; z < end_z; ++z) {
        auto const layer{values.subspan(static_cast<size_t>(z) * plane_size, plane_size)};
        for (int32 xy{}; xy < plane_size; ++xy) {
            if (projection == Projection::Maximum) {
                plane.values[xy] = FMath::Max(plane.values[xy], layer[xy]);
            } else {
                plane.values[xy] += layer[xy];
            }
        }
    }

    projected_range_ = {0.f, 0.f};
    for (float value : plane.values) {
        projected_range_.min = FMath::Min(projected_range_.min, value);
        projected_range_.max = FMath::Max(projected_range_.max, value);
    }
    if (projected_range_.min == projected_range_.max) {
        projected_range_.max = 1.f;
    }

    constexpr double cm_per_km{100000.};
    verify(chart_->set_domain({
        static_cast<float>(grid.origin.x() / cm_per_km),
        static_cast<float>((grid.origin.x() + plane.columns * grid.cell_size.x()) / cm_per_km),
        static_cast<float>(grid.origin.y() / cm_per_km),
        static_cast<float>((grid.origin.y() + plane.rows * grid.cell_size.y()) / cm_per_km),
    }));
    verify(chart_->set_grid(MoveTemp(plane)));
    revision_ = grid.revision;
}

void FInfluenceHeatmap::draw(UGameViewportClient* viewport,
                             presentation::InfluenceGridView const& grid) {
    using namespace influence_heatmap;
    if (!viewport || grid.values.empty() || !SlateIM::CanUpdateSlateIM()) {
        return;
    }
    SlateIM::FViewportParams params{};
    params.Layout.ZOrder = 10001;
    params.Layout.Anchors = FAnchors{1.f, 1.f};
    params.Layout.Alignment = {1.f, 1.f};
    params.Layout.Offset = {-12.f, -12.f};
    if (SlateIM::BeginViewportRoot(TEXT("SpaceGame.InfluenceGrid"), viewport, params)) {
        if (!chart_) {
            FHeatmap2DStyle style;
            style.desired_size = {270.f, 180.f};
            chart_ = SNew(SHeatmap2D).Style(style).ValueRange(colour_range_);
        }

        static FSlateColorBrush const background{FLinearColor{0.02f, 0.02f, 0.02f, 0.85f}};
        static TArray<FString> const teams{[] {
            TArray<FString> names{TEXT("All teams")};
            for (auto const team : EnumTraits<Team>::values) {
                names.Add(FName::NameToDisplayString(to_fstring(to_string(team)), false));
            }
            return names;
        }()};
        static TArray<FString> const field_names{[] {
            TArray<FString> names;
            for (auto const& field : fields) {
                names.Emplace(field.label);
            }
            return names;
        }()};
        static TArray<FString> const projections{
            TEXT("XY maximum"), TEXT("XY sum"), TEXT("Z slice")};

        SlateIM::BeginBorder(&background, {.bAbsorbMouse = false, .ContentPadding = FMargin{6.f}});
        SlateIM::BeginVerticalStack();
        SlateIM::Text(FString::Printf(TEXT("Influence grid (km)   Skipped outside grid: %u"),
                                      grid.out_of_volume_count));
        SlateIM::BeginHorizontalStack();
        bool changed{SlateIM::ComboBox(teams, team_index_)};
        changed |= SlateIM::ComboBox(field_names, field_index_);
        SlateIM::EndHorizontalStack();
        SlateIM::BeginHorizontalStack();
        changed |= SlateIM::ComboBox(projections, projection_index_);
        auto const maximum_slice{grid.dimensions.z() - 1};
        auto const valid_slice{FMath::Clamp(slice_, 0, maximum_slice)};
        changed |= valid_slice != slice_;
        slice_ = valid_slice;
        if (static_cast<Projection>(projection_index_) == Projection::Slice) {
            changed |= SlateIM::SpinBox(slice_, {.Min = 0, .Max = maximum_slice});
        }
        SlateIM::EndHorizontalStack();
        if (changed || !revision_.IsSet() || revision_.GetValue() != grid.revision) {
            update_projection(grid);
        }

        SlateIM::BeginHorizontalStack();
        SlateIM::CheckBox(auto_range_, {.Label = TEXT("Auto range")});
        if (auto_range_) {
            colour_range_ = projected_range_;
            SlateIM::Text(
                FString::Printf(TEXT("%.3g to %.3g"), colour_range_.min, colour_range_.max));
        } else {
            SlateIM::Text(TEXT("Min"));
            SlateIM::MinWidth(48.f);
            SlateIM::SpinBox(colour_range_.min);
            SlateIM::Text(TEXT("Max"));
            SlateIM::MinWidth(48.f);
            SlateIM::SpinBox(colour_range_.max);
        }
        SlateIM::EndHorizontalStack();
        if (!is_positive_finite(colour_range_)) {
            SlateIM::Text(TEXT("Minimum must be below maximum"));
        } else if (colour_range_ != chart_->get_value_range()) {
            verify(chart_->set_value_range(colour_range_));
        }
        SlateIM::Widget(chart_.ToSharedRef());
        SlateIM::EndVerticalStack();
        SlateIM::EndBorder();
    }
    SlateIM::EndRoot();
}
}
