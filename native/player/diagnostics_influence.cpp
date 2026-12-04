#include "player/diagnostics_influence.h"

#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/vector_value_math.h>

#include <imgui.h>
#include <implot.h>
#include <implot3d.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <span>
#include <vector>

namespace ioj {
namespace influence_diagnostics {
using sim::tasks::InfluenceField;
using sim::tasks::InfluenceGrid;

enum class Projection { Volume, Maximum, Sum, Slice };

inline constexpr char const* fields[]{"Population",
                                      "Capital strength",
                                      "Fighter strength",
                                      "Combat strength",
                                      "Desired fighter strength",
                                      "Protection deficit",
                                      "Committed defence"};
static_assert(std::size(fields) == sim::tasks::influence_field_count);
inline constexpr char const* projections[]{"3D cells", "XY maximum", "XY sum", "Z slice"};
inline constexpr double cm_per_km{100000.};

auto project(std::span<float const> values,
             InfluenceGrid::Coordinates dims,
             Projection projection,
             int slice) -> std::vector<float> {
    auto const layer_size{static_cast<std::size_t>(dims.x()) * dims.y()};
    std::vector<float> result(layer_size);
    auto const first_z{projection == Projection::Slice ? slice : 0};
    auto const end_z{projection == Projection::Slice ? slice + 1 : dims.z()};
    for (auto z{first_z}; z < end_z; ++z) {
        auto const layer{values.subspan(static_cast<std::size_t>(z) * layer_size, layer_size)};
        for (int y{}; y < dims.y(); ++y) {
            // ImPlot's first heatmap row is at the top. Grid row zero is at minimum world Y.
            auto const src{static_cast<std::size_t>(y) * dims.x()};
            auto const dst{layer_size - src - dims.x()};
            for (int x{}; x < dims.x(); ++x) {
                auto& cell{result[dst + x]};
                auto const value{layer[src + x]};
                if (z == first_z) {
                    cell = value;
                } else if (projection == Projection::Maximum) {
                    cell = std::max(cell, value);
                } else {
                    cell += value;
                }
            }
        }
    }
    return result;
}

auto colour_map(InfluenceField field) -> ImPlotColormap {
    return field == InfluenceField::ProtectionDeficit ? ImPlotColormap_RdBu
                                                      : ImPlotColormap_Viridis;
}
}

void DiagnosticsInfluence::rebuild(sim::tasks::InfluenceGrid const& grid) {
    using namespace influence_diagnostics;
    auto const field{static_cast<InfluenceField>(field_)};
    auto const projection{static_cast<Projection>(projection_)};
    std::optional<Team> team;
    if (team_ > 0) {
        team = EnumTraits<Team>::values[team_ - 1];
    }
    auto values{grid.field_values(field, team)};
    if (projection != Projection::Volume) {
        plane_ = project(values, grid.dimensions(), projection, slice_);
        values = plane_;
    }

    if (auto_range_) {
        auto const range{std::ranges::minmax(values)};
        colour_range_[0] = std::min(range.min, 0.f);
        colour_range_[1] = std::max(range.max, 0.f);
        if (field == InfluenceField::ProtectionDeficit) {
            auto const magnitude{std::max(-colour_range_[0], colour_range_[1])};
            colour_range_[0] = -magnitude;
            colour_range_[1] = magnitude;
        }
        if (colour_range_[0] == colour_range_[1]) {
            colour_range_[1] = 1.f;
        }
    }

    revision_ = grid.revision();
    if (projection != Projection::Volume || !(colour_range_[0] < colour_range_[1]) ||
        !std::isfinite(colour_range_[0]) || !std::isfinite(colour_range_[1])) {
        return;
    }
    xs_.clear();
    ys_.clear();
    zs_.clear();
    colours_.clear();
    auto const map{colour_map(field)};
    auto const count{values.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const value{values[index]};
        if (value == 0.f || std::abs(value) < threshold_) {
            continue;
        }
        auto const position{grid.cell_centre(index) / cm_per_km};
        xs_.push_back(static_cast<float>(position.x()));
        ys_.push_back(static_cast<float>(position.y()));
        zs_.push_back(static_cast<float>(position.z()));
        auto const t{std::clamp(
            (value - colour_range_[0]) / (colour_range_[1] - colour_range_[0]), 0.f, 1.f)};
        colours_.push_back(ImGui::ColorConvertFloat4ToU32(ImPlot::SampleColormap(t, map)));
    }
}

void DiagnosticsInfluence::draw(sim::tasks::InfluenceGrid const& grid) {
    using namespace influence_diagnostics;
    if (grid.cell_count() == 0) {
        ImGui::TextUnformatted("Waiting for the influence grid");
        return;
    }

    static constexpr auto teams{[] {
        std::array<char const*, enum_count<Team>() + 1> names{};
        names[0] = "All teams";
        for (auto const team : EnumTraits<Team>::values) {
            names[static_cast<std::size_t>(team) + 1] = to_string(team).data();
        }
        return names;
    }()};
    bool changed{revision_ != grid.revision()};
    changed |= ImGui::Combo("Team", &team_, teams.data(), static_cast<int>(teams.size()));
    changed |= ImGui::Combo("Field", &field_, fields, static_cast<int>(std::size(fields)));
    changed |=
        ImGui::Combo("View", &projection_, projections, static_cast<int>(std::size(projections)));

    auto const dims{grid.dimensions()};
    auto const projection{static_cast<Projection>(projection_)};
    if (projection == Projection::Volume) {
        changed |= ImGui::InputFloat("Minimum absolute value", &threshold_, 0.1f, 1.f, "%.3g");
        threshold_ = std::max(0.f, threshold_);
    } else if (projection == Projection::Slice) {
        slice_ = std::clamp(slice_, 0, dims.z() - 1);
        changed |= ImGui::SliderInt("Z slice", &slice_, 0, dims.z() - 1);
    }
    changed |= ImGui::Checkbox("Auto colour range", &auto_range_);
    if (!auto_range_) {
        changed |= ImGui::InputFloat2("Colour range", colour_range_, "%.3g");
    }
    if (changed) {
        rebuild(grid);
    }
    ImGui::Text("Grid %d x %d x %d   Outside grid: %u",
                dims.x(),
                dims.y(),
                dims.z(),
                grid.out_of_volume_count());
    auto const minimum{colour_range_[0]};
    auto const maximum{colour_range_[1]};
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum >= maximum) {
        ImGui::TextUnformatted("Choose a finite colour minimum below the maximum.");
        return;
    }

    auto const low{grid.origin() / cm_per_km};
    auto const high{low + Vector3d{dims} * grid.cell_size() / cm_per_km};
    auto const map{colour_map(static_cast<InfluenceField>(field_))};
    auto const available{ImGui::GetContentRegionAvail()};
    ImVec2 const plot_size{std::max(120.f, available.x - 85.f), std::max(120.f, available.y)};
    if (projection == Projection::Volume) {
        if (ImPlot3D::BeginPlot("##Influence3D", plot_size, ImPlot3DFlags_NoLegend)) {
            ImPlot3D::SetupAxes("X (km)", "Y (km)", "Z (km)");
            ImPlot3D::SetupAxesLimits(low.x(), high.x(), low.y(), high.y(), low.z(), high.z());
            auto const extent{high - low};
            auto const longest{std::max({extent.x(), extent.y(), extent.z()})};
            ImPlot3D::SetupBoxScale(
                extent.x() / longest, extent.y() / longest, extent.z() / longest);
            if (!xs_.empty()) {
                ImPlot3DSpec style;
                style.Marker = ImPlot3DMarker_Square;
                style.MarkerSize = 3.f;
                style.MarkerLineColors = colours_.data();
                style.MarkerFillColors = colours_.data();
                ImPlot3D::PlotScatter("Cells",
                                      xs_.data(),
                                      ys_.data(),
                                      zs_.data(),
                                      static_cast<int>(xs_.size()),
                                      style);
            }
            ImPlot3D::EndPlot();
        }
    } else {
        ImPlot::PushColormap(map);
        if (ImPlot::BeginPlot(
                "##Influence2D", plot_size, ImPlotFlags_NoLegend | ImPlotFlags_Equal)) {
            ImPlot::SetupAxes("X (km)", "Y (km)");
            ImPlot::SetupAxesLimits(low.x(), high.x(), low.y(), high.y());
            ImPlot::PlotHeatmap("Cells",
                                plane_.data(),
                                dims.y(),
                                dims.x(),
                                minimum,
                                maximum,
                                nullptr,
                                {low.x(), low.y()},
                                {high.x(), high.y()});
            ImPlot::EndPlot();
        }
        ImPlot::PopColormap();
    }
    ImGui::SameLine();
    ImPlot::ColormapScale(
        "##InfluenceScale", minimum, maximum, {76.f, plot_size.y}, "%.2g", 0, map);
}
}
