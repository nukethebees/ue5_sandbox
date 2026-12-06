#include "player/diagnostics_influence.h"

#include "player/diagnostics_number.h"
#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/vector_value_math.h>

#include <imgui.h>
#include <implot.h>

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

enum class Projection { Lattice, Maximum, Sum, Slice };

inline constexpr char const* fields[]{"Population",
                                      "Capital strength",
                                      "Fighter strength",
                                      "Combat strength",
                                      "Desired fighter strength",
                                      "Protection deficit",
                                      "Committed defence"};
static_assert(std::size(fields) == sim::tasks::influence_field_count);
inline constexpr char const* projections[]{"3D lattice", "XY maximum", "XY sum", "Z slice"};
inline constexpr double cm_per_km{100000.};

auto clipped_cell(double cell, int count) -> int {
    return static_cast<int>(std::clamp(cell, 0., static_cast<double>(count)));
}

auto strongest(float a, float b) -> float {
    return std::abs(a) >= std::abs(b) ? a : b;
}

void cache_lattice(std::vector<DiagnosticsLatticeEdge>& edges,
                   std::vector<std::size_t>& layer_offsets,
                   InfluenceGrid const& grid,
                   std::span<float const> values,
                   InfluenceGrid::Coordinates first,
                   InfluenceGrid::Coordinates end) {
    auto const origin{grid.origin() / cm_per_km};
    auto const step{grid.cell_size() / cm_per_km};
    Vector2d const along_x{step.x(), 0.};
    Vector2d const along_y{0., step.y()};
    auto const stride{static_cast<std::size_t>(grid.dimensions().x())};
    auto const append{[&](Vector2d start, Vector2d delta, float value) {
        if (value != 0.f) {
            edges.push_back({Vector2f{start}, Vector2f{start + delta}, value});
        }
    }};
    for (auto z{first.z()}; z < end.z(); ++z) {
        layer_offsets.push_back(edges.size());
        for (auto y{first.y()}; y < end.y(); ++y) {
            auto index{grid.index_at({first.x(), y, z})};
            for (auto x{first.x()}; x < end.x(); ++x, ++index) {
                auto const value{values[index]};
                auto const below{y == first.y() ? 0.f : values[index - stride]};
                auto const left{x == first.x() ? 0.f : values[index - 1]};
                if (value == 0.f && below == 0.f && left == 0.f) {
                    continue;
                }

                // Each cell owns its lower X/Y boundaries. Close the two outer sides once.
                Vector2d const corner{origin.x() + x * step.x(), origin.y() + y * step.y()};
                append(corner, along_x, strongest(below, value));
                append(corner, along_y, strongest(left, value));
                if (x + 1 == end.x()) {
                    append(corner + along_x, along_y, value);
                }
                if (y + 1 == end.y()) {
                    append(corner + along_y, along_x, value);
                }
            }
        }
    }
    layer_offsets.push_back(edges.size());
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
    auto const values{grid.field_values(field, team)};
    auto const local_dims{end_cell_ - first_cell_};
    edges_.clear();
    layer_offsets_.clear();
    plane_.clear();
    revision_ = grid.revision();
    float minimum{};
    float maximum{};
    if (local_dims.x() > 0 && local_dims.y() > 0 && local_dims.z() > 0) {
        if (projection == Projection::Lattice) {
            cache_lattice(edges_, layer_offsets_, grid, values, first_cell_, end_cell_);
            if (auto_range_) {
                int previous{-1};
                for (int layer : sampled_layers_) {
                    if (layer < 0 || layer == previous) {
                        continue;
                    }
                    previous = layer;
                    for (auto i{layer_offsets_[layer]}; i < layer_offsets_[layer + 1]; ++i) {
                        auto const value{edges_[i].value};
                        if (std::abs(value) >= threshold_) {
                            minimum = std::min(minimum, value);
                            maximum = std::max(maximum, value);
                        }
                    }
                }
            }
        } else {
            plane_.resize(static_cast<std::size_t>(local_dims.x()) * local_dims.y());
            auto const first_z{projection == Projection::Slice ? slice_ : first_cell_.z()};
            auto const end_z{projection == Projection::Slice ? slice_ + 1 : end_cell_.z()};
            for (auto z{first_z}; z < end_z; ++z) {
                for (auto y{first_cell_.y()}; y < end_cell_.y(); ++y) {
                    auto index{grid.index_at({first_cell_.x(), y, z})};
                    // ImPlot's top row corresponds to the highest world Y.
                    auto xy{static_cast<std::size_t>(end_cell_.y() - 1 - y) * local_dims.x()};
                    for (auto x{first_cell_.x()}; x < end_cell_.x(); ++x, ++xy, ++index) {
                        auto const value{values[index]};
                        if (z == first_z) {
                            plane_[xy] = value;
                        } else if (projection == Projection::Maximum) {
                            plane_[xy] = std::max(plane_[xy], value);
                        } else {
                            plane_[xy] += value;
                        }
                    }
                }
            }
            if (auto_range_) {
                auto const range{std::ranges::minmax(plane_)};
                minimum = std::min(0.f, range.min);
                maximum = std::max(0.f, range.max);
            }
        }
    }

    if (auto_range_) {
        if (field == InfluenceField::ProtectionDeficit) {
            maximum = std::max(-minimum, maximum);
            minimum = -maximum;
        }
        colour_range_[0] = minimum;
        colour_range_[1] = minimum == maximum ? 1.f : maximum;
    }
}

void DiagnosticsInfluence::draw(sim::tasks::InfluenceGrid const& grid,
                                std::optional<Vector3d> player_position_cm,
                                Vector3d view_size_km,
                                int default_slice_count) {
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
    auto const origin{grid.origin()};
    auto const cell_size{grid.cell_size()};
    auto low_cm{origin};
    auto high_cm{origin + Vector3d{dims} * cell_size};
    InfluenceGrid::Coordinates first{};
    auto end{dims};
    if (player_position_cm) {
        for (auto extent : view_size_km.elements) {
            if (!std::isfinite(extent) || extent <= 0.) {
                ImGui::TextUnformatted(
                    "Each influence view dimension must be positive and finite.");
                return;
            }
        }
        auto const half_size{view_size_km * (0.5 * cm_per_km)};
        low_cm = *player_position_cm - half_size;
        high_cm = *player_position_cm + half_size;
        for (std::size_t axis{}; axis < 3; ++axis) {
            first[axis] = clipped_cell(std::floor((low_cm[axis] - origin[axis]) / cell_size[axis]),
                                       dims[axis]);
            end[axis] = clipped_cell(std::ceil((high_cm[axis] - origin[axis]) / cell_size[axis]),
                                     dims[axis]);
        }
    }
    changed |= first != first_cell_ || end != end_cell_;
    first_cell_ = first;
    end_cell_ = end;
    auto const local_dims{end - first};
    auto const has_cells{local_dims.x() > 0 && local_dims.y() > 0 && local_dims.z() > 0};

    auto const projection{static_cast<Projection>(projection_)};
    if (projection == Projection::Lattice) {
        if (slice_count_ == 0) {
            slice_count_ = default_slice_count;
        }
        changed |= ImGui::SliderInt(
            "Displayed Z slices", &slice_count_, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        auto const slice_spacing{(high_cm.z() - low_cm.z()) / slice_count_};
        ImGui::Text("Slice spacing %s km",
                    diagnostics_number(slice_spacing / cm_per_km, "{:.3g}").c_str());
        sampled_layers_.resize(slice_count_, -1);
        for (int i{}; i < slice_count_; ++i) {
            auto const z{low_cm.z() + (i + 0.5) * slice_spacing};
            auto const cell{std::floor((z - origin.z()) / cell_size.z())};
            auto const layer{
                cell >= first.z() && cell < end.z() ? static_cast<int>(cell) - first.z() : -1};
            changed |= sampled_layers_[i] != layer;
            sampled_layers_[i] = layer;
        }
        changed |= ImGui::InputFloat("Minimum absolute value", &threshold_, 0.1f, 1.f, "%.3g");
        threshold_ = std::max(0.f, threshold_);
    } else if (projection == Projection::Slice && has_cells) {
        auto const base{
            player_position_cm
                ? clipped_cell(std::floor((player_position_cm->z() - origin.z()) / cell_size.z()),
                               dims.z() - 1)
                : 0};
        auto selected{std::clamp(base + slice_offset_, first.z(), end.z() - 1)};
        if (ImGui::SliderInt("Z slice", &selected, first.z(), end.z() - 1)) {
            slice_offset_ = selected - base;
        }
        changed |= slice_ != selected;
        slice_ = selected;
    }
    changed |= ImGui::Checkbox("Auto colour range", &auto_range_);
    if (!auto_range_) {
        changed |= ImGui::InputFloat2("Colour range", colour_range_, "%.3g");
    }
    if (changed) {
        rebuild(grid);
    }
    ImGui::Text("Visible cells %s x %s x %s   Outside grid: %s",
                diagnostics_number(local_dims.x()).c_str(),
                diagnostics_number(local_dims.y()).c_str(),
                diagnostics_number(local_dims.z()).c_str(),
                diagnostics_number(grid.out_of_volume_count()).c_str());
    auto const minimum{colour_range_[0]};
    auto const maximum{colour_range_[1]};
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || minimum >= maximum) {
        ImGui::TextUnformatted("Choose a finite colour minimum below the maximum.");
        return;
    }

    auto const low{low_cm / cm_per_km};
    auto const high{high_cm / cm_per_km};
    auto const map{colour_map(static_cast<InfluenceField>(field_))};
    auto const available{ImGui::GetContentRegionAvail()};
    ImVec2 const plot_size{std::max(120.f, available.x - 85.f), std::max(320.f, available.y)};
    ImGui::PushID(static_cast<int>(plot_epoch_));
    ImGui::PushID(player_position_cm ? "player" : "observer");
    auto const cell_low{(origin + Vector3d{first} * cell_size) / cm_per_km};
    auto const cell_high{(origin + Vector3d{end} * cell_size) / cm_per_km};
    if (projection == Projection::Lattice) {
        lattice_.draw(edges_,
                      layer_offsets_,
                      sampled_layers_,
                      low,
                      high,
                      cell_low,
                      cell_high,
                      local_dims.elements,
                      threshold_,
                      minimum,
                      maximum,
                      map);
    } else {
        ImPlot::PushColormap(map);
        if (ImPlot::BeginPlot("##Influence2D", plot_size, ImPlotFlags_NoLegend)) {
            ImPlot::SetupAxes("X (km)", "Y (km)");
            ImPlot::SetupAxesLimits(low.x(),
                                    high.x(),
                                    low.y(),
                                    high.y(),
                                    player_position_cm ? ImPlotCond_Always : ImPlotCond_Once);
            if (has_cells) {
                ImPlot::PlotHeatmap("Cells",
                                    plane_.data(),
                                    local_dims.y(),
                                    local_dims.x(),
                                    minimum,
                                    maximum,
                                    nullptr,
                                    {cell_low.x(), cell_low.y()},
                                    {cell_high.x(), cell_high.y()});
            }
            ImPlot::EndPlot();
        }
        ImPlot::PopColormap();
    }
    auto const scale_height{projection == Projection::Lattice ? ImGui::GetItemRectSize().y
                                                              : plot_size.y};
    ImGui::SameLine();
    ImPlot::ColormapScale(
        "##InfluenceScale", minimum, maximum, {76.f, scale_height}, "%.2g", 0, map);
    ImGui::PopID();
    ImGui::PopID();
}
}
