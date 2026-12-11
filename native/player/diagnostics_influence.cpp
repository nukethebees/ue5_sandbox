#include "player/diagnostics_influence.h"

#include "player/diagnostics_influence_sample.h"
#include "player/diagnostics_number.h"
#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/team_array.h>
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

inline constexpr char const* fields[]{"Population",
                                      "Capital strength",
                                      "Fighter strength",
                                      "Combat strength",
                                      "Desired fighter strength",
                                      "Protection deficit",
                                      "Committed defence",
                                      "Recent combat losses"};
static_assert(std::size(fields) == sim::tasks::influence_field_count);
inline constexpr char const* projections[]{"3D lattice", "XY maximum", "XY sum", "Z slice"};
inline constexpr double cm_per_km{100000.};

auto clipped_cell(double cell, int count) -> int {
    return static_cast<int>(std::clamp(cell, 0., static_cast<double>(count)));
}

auto team_palette(settings::TeamColours const& colours) -> TeamArray<Vector3f> {
    auto const rgb{[](SrgbColour const& colour) -> Vector3f {
        return {colour.r / 255.f, colour.g / 255.f, colour.b / 255.f};
    }};
    return TeamArray<Vector3f>{std::array{rgb(colours.white),
                                          rgb(colours.red),
                                          rgb(colours.green),
                                          rgb(colours.blue),
                                          rgb(colours.magenta),
                                          rgb(colours.yellow)}};
}

auto uses_team_colours(int team_selection, InfluenceField field) -> bool {
    return team_selection == 0 && field != InfluenceField::ProtectionDeficit;
}

struct FieldSamples {
    auto at(std::size_t index) const -> InfluenceSample {
        InfluenceSample sample{values[index]};
        if (palette && sample.value > 0.f) {
            for (auto team : EnumTraits<Team>::values) {
                sample.weighted_colour += (*palette)[team] * contributions[team][index];
            }
        }
        return sample;
    }

    std::span<float const> values;
    TeamArray<Vector3f> const* palette{};
    TeamArray<std::span<float const>> contributions;
};

auto packed_colour(InfluenceSample const& sample) -> ImU32 {
    auto const rgb{sample.display_colour()};
    return ImGui::ColorConvertFloat4ToU32({rgb.x(), rgb.y(), rgb.z(), 1.f});
}

void cache_lattice(std::vector<DiagnosticsLatticeEdge>& edges,
                   std::vector<std::size_t>& layer_offsets,
                   InfluenceGrid const& grid,
                   FieldSamples const& samples,
                   InfluenceGrid::Coordinates first,
                   InfluenceGrid::Coordinates end) {
    auto const origin{grid.origin() / cm_per_km};
    auto const step{grid.cell_size() / cm_per_km};
    Vector2d const along_x{step.x(), 0.};
    Vector2d const along_y{0., step.y()};
    auto const stride{static_cast<std::size_t>(grid.dimensions().x())};
    auto const append{[&](Vector2d start, Vector2d delta, InfluenceSample const& sample) {
        if (sample.value != 0.f) {
            edges.push_back({Vector2f{start},
                             Vector2f{start + delta},
                             sample.value,
                             samples.palette ? packed_colour(sample) : 0u});
        }
    }};
    for (auto z{first.z()}; z < end.z(); ++z) {
        layer_offsets.push_back(edges.size());
        for (auto y{first.y()}; y < end.y(); ++y) {
            auto index{grid.index_at({first.x(), y, z})};
            for (auto x{first.x()}; x < end.x(); ++x, ++index) {
                auto const cell{samples.at(index)};
                auto const below{y == first.y() ? InfluenceSample{} : samples.at(index - stride)};
                auto const left{x == first.x() ? InfluenceSample{} : samples.at(index - 1)};
                if (cell.value == 0.f && below.value == 0.f && left.value == 0.f) {
                    continue;
                }

                // Each cell owns its lower X/Y boundaries. Close the two outer sides once.
                Vector2d const corner{origin.x() + x * step.x(), origin.y() + y * step.y()};
                append(corner, along_x, strongest_edge(below, cell));
                append(corner, along_y, strongest_edge(left, cell));
                if (x + 1 == end.x()) {
                    append(corner + along_x, along_y, cell);
                }
                if (y + 1 == end.y()) {
                    append(corner + along_y, along_x, cell);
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
auto strength_colour_map() -> ImPlotColormap {
    constexpr char name[]{"Team influence strength"};
    auto const existing{ImPlot::GetColormapIndex(name)};
    if (existing >= 0) {
        return existing;
    }
    constexpr ImU32 ramp[]{IM_COL32_BLACK, IM_COL32_WHITE};
    return ImPlot::AddColormap(name, ramp, 2, false);
}

void draw_team_key(settings::TeamColours const& colours) {
    auto const palette{team_palette(colours)};
    auto const size{ImGui::GetTextLineHeight()};
    auto const right{ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x};
    for (auto team : EnumTraits<Team>::values) {
        auto const name{to_string(team)};
        auto const width{size + ImGui::CalcTextSize(name.data()).x +
                         2.f * ImGui::GetStyle().ItemSpacing.x};
        if (team != Team::White && ImGui::GetItemRectMax().x + width < right) {
            ImGui::SameLine();
        }
        auto const start{ImGui::GetCursorScreenPos()};
        ImGui::GetWindowDrawList()->AddRectFilled(
            start, {start.x + size, start.y + size}, packed_colour({1.f, palette[team]}));
        ImGui::Dummy({size, size});
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::TextUnformatted(name.data());
    }
}

void draw_team_plane(std::span<float const> values,
                     std::span<ImU32 const> colours,
                     int width,
                     int height,
                     Vector3d low,
                     Vector3d high,
                     float minimum,
                     float maximum) {
    auto const dx{(high.x() - low.x()) / width};
    auto const dy{(high.y() - low.y()) / height};
    ImPlot::PushPlotClipRect();
    auto* const list{ImPlot::GetPlotDrawList()};
    std::size_t index{};
    for (int row{}; row < height; ++row) {
        auto const y{high.y() - row * dy};
        for (int column{}; column < width; ++column, ++index) {
            if (colours[index] == 0 || values[index] <= minimum) {
                continue;
            }
            auto const x{low.x() + column * dx};
            auto const brightness{
                std::clamp((values[index] - minimum) / (maximum - minimum), 0.f, 1.f)};
            list->AddRectFilled(ImPlot::PlotToPixels(x, y),
                                ImPlot::PlotToPixels(x + dx, y - dy),
                                ImGui::GetColorU32(colours[index], brightness));
        }
    }
    ImPlot::PopPlotClipRect();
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
    auto const palette{team_palette(colours_)};
    auto const blend{uses_team_colours(team_, field)};
    FieldSamples samples{grid.field_values(field, team), blend ? &palette : nullptr, {}};
    if (blend) {
        for (auto faction : EnumTraits<Team>::values) {
            samples.contributions[faction] = grid.field_values(field, faction);
        }
    }
    auto const local_dims{end_cell_ - first_cell_};
    edges_.clear();
    layer_offsets_.clear();
    plane_.clear();
    plane_colours_.clear();
    revision_ = grid.revision();
    float minimum{};
    float maximum{};
    if (local_dims.x() > 0 && local_dims.y() > 0 && local_dims.z() > 0) {
        if (projection == Projection::Lattice) {
            cache_lattice(edges_, layer_offsets_, grid, samples, first_cell_, end_cell_);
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
            std::vector<InfluenceSample> projected(plane_.size());
            auto const first_z{projection == Projection::Slice ? slice_ : first_cell_.z()};
            auto const end_z{projection == Projection::Slice ? slice_ + 1 : end_cell_.z()};
            for (auto z{first_z}; z < end_z; ++z) {
                for (auto y{first_cell_.y()}; y < end_cell_.y(); ++y) {
                    auto index{grid.index_at({first_cell_.x(), y, z})};
                    // ImPlot's top row corresponds to the highest world Y.
                    auto xy{static_cast<std::size_t>(end_cell_.y() - 1 - y) * local_dims.x()};
                    for (auto x{first_cell_.x()}; x < end_cell_.x(); ++x, ++xy, ++index) {
                        auto const sample{samples.at(index)};
                        if (z == first_z) {
                            projected[xy] = sample;
                        } else {
                            projected[xy].project(sample, projection);
                        }
                    }
                }
            }
            for (std::size_t i{}; i < projected.size(); ++i) {
                plane_[i] = projected[i].value;
                if (blend) {
                    plane_colours_.push_back(projected[i].value > 0.f ? packed_colour(projected[i])
                                                                      : 0u);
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
                                settings::TeamColours const& colours,
                                Vector3d focus_position_cm,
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
    bool changed{revision_ != grid.revision() || colours != colours_};
    colours_ = colours;
    changed |= ImGui::Combo("Team", &team_, teams.data(), static_cast<int>(teams.size()));
    changed |= ImGui::Combo("Field", &field_, fields, static_cast<int>(std::size(fields)));
    changed |=
        ImGui::Combo("View", &projection_, projections, static_cast<int>(std::size(projections)));

    auto const dims{grid.dimensions()};
    auto const origin{grid.origin()};
    auto const cell_size{grid.cell_size()};
    for (auto extent : view_size_km.elements) {
        if (!std::isfinite(extent) || extent <= 0.) {
            ImGui::TextUnformatted("Each influence view dimension must be positive and finite.");
            return;
        }
    }
    auto const half_size{view_size_km * (0.5 * cm_per_km)};
    auto const low_cm{focus_position_cm - half_size};
    auto const high_cm{focus_position_cm + half_size};
    InfluenceGrid::Coordinates first{};
    InfluenceGrid::Coordinates end{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        first[axis] =
            clipped_cell(std::floor((low_cm[axis] - origin[axis]) / cell_size[axis]), dims[axis]);
        end[axis] =
            clipped_cell(std::ceil((high_cm[axis] - origin[axis]) / cell_size[axis]), dims[axis]);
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
        auto const base{clipped_cell(
            std::floor((focus_position_cm.z() - origin.z()) / cell_size.z()), dims.z() - 1)};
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
    auto const field{static_cast<InfluenceField>(field_)};
    auto const blend{uses_team_colours(team_, field)};
    if (blend) {
        draw_team_key(colours_);
    }
    auto const map{blend ? strength_colour_map() : colour_map(field)};
    auto const available{ImGui::GetContentRegionAvail()};
    ImVec2 const plot_size{std::max(120.f, available.x - 85.f), std::max(320.f, available.y)};
    ImGui::PushID(static_cast<int>(plot_epoch_));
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
            ImPlot::SetupAxesLimits(low.x(), high.x(), low.y(), high.y(), ImPlotCond_Always);
            if (has_cells && blend) {
                draw_team_plane(plane_,
                                plane_colours_,
                                local_dims.x(),
                                local_dims.y(),
                                cell_low,
                                cell_high,
                                minimum,
                                maximum);
            } else if (has_cells) {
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
}
}
