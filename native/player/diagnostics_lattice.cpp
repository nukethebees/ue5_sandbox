#include "player/diagnostics_lattice.h"

#include "player/diagnostics_number.h"
#include <ioj/vector_value_math.h>

#include <imgui.h>
#include <implot.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>

namespace ioj {
void DiagnosticsLattice::draw(std::span<DiagnosticsLatticeEdge const> edges,
                              std::span<std::size_t const> layer_offsets,
                              std::span<int const> sampled_layers,
                              Vector3d view_low_km,
                              Vector3d view_high_km,
                              Vector3d grid_low_km,
                              Vector3d grid_high_km,
                              std::array<int, 3> dimensions,
                              float threshold,
                              float minimum,
                              float maximum,
                              int colormap) {
    if (ImGui::TreeNode("Camera")) {
        ImGui::SliderFloat("Yaw", &yaw_degrees_, -180.f, 180.f, "%.0f deg");
        ImGui::SliderFloat("Pitch", &pitch_degrees_, 0.f, 85.f, "%.0f deg");
        ImGui::SliderFloat("Zoom", &zoom_, 0.25f, 4.f, "%.2fx");
        ImGui::SliderFloat("Layer separation", &separation_, 0.f, 3.f, "%.2fx");
        ImGui::TreePop();
    }

    auto const available{ImGui::GetContentRegionAvail()};
    ImVec2 const size{std::max(120.f, available.x - 85.f), std::max(180.f, available.y)};
    ImGui::InvisibleButton("##InfluenceLattice", size);
    auto const low{ImGui::GetItemRectMin()};
    auto const high{ImGui::GetItemRectMax()};
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    auto const& io{ImGui::GetIO()};
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        yaw_degrees_ = std::remainder(yaw_degrees_ + io.MouseDelta.x * 0.4f, 360.f);
        pitch_degrees_ = std::clamp(pitch_degrees_ - io.MouseDelta.y * 0.3f, 0.f, 85.f);
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.f) {
        zoom_ = std::clamp(zoom_ * std::pow(1.15f, io.MouseWheel), 0.25f, 4.f);
    }
    if (dimensions[0] == 0 || dimensions[1] == 0 || dimensions[2] == 0) {
        return;
    }

    auto const extent{view_high_km - view_low_km};
    auto const centre{(view_low_km + view_high_km) * 0.5};
    auto const yaw{yaw_degrees_ * std::numbers::pi / 180.};
    auto const pitch{pitch_degrees_ * std::numbers::pi / 180.};
    auto const cos_yaw{std::cos(yaw)};
    auto const sin_yaw{std::sin(yaw)};
    auto const sin_pitch{std::sin(pitch)};
    auto const plane_width{std::abs(cos_yaw) * extent.x() + std::abs(sin_yaw) * extent.y()};
    auto const plane_height{sin_pitch *
                            (std::abs(sin_yaw) * extent.x() + std::abs(cos_yaw) * extent.y())};
    auto const label_width{ImGui::CalcTextSize("Z -00.00 km").x + 8.f};
    auto const plot_width{std::max(1.f, size.x - label_width - 12.f)};
    auto const plot_height{size.y - ImGui::GetTextLineHeight() - 10.f};
    auto const plane_fraction{sampled_layers.size() == 1 ? 1. : 0.33};
    auto const xy_scale{std::min(plot_width / plane_width,
                                 plot_height * plane_fraction / std::max(plane_height, 1.e-12))};
    auto const z_scale{separation_ * std::cos(pitch) * (plot_height - xy_scale * plane_height) /
                       extent.z()};
    auto const screen_centre_x{low.x + (size.x - label_width) * 0.5f};
    auto const screen_centre_y{low.y + size.y * 0.5f};
    auto const project = [&](double x, double y, double z) -> ImVec2 {
        x -= centre.x();
        y -= centre.y();
        auto const horizontal{(cos_yaw * x - sin_yaw * y) * xy_scale};
        auto const vertical{(sin_yaw * x + cos_yaw * y) * xy_scale * sin_pitch +
                            (z - centre.z()) * z_scale};
        return {screen_centre_x + static_cast<float>(horizontal * zoom_),
                screen_centre_y - static_cast<float>(vertical * zoom_)};
    };

    auto const x0{std::max(view_low_km.x(), grid_low_km.x())};
    auto const y0{std::max(view_low_km.y(), grid_low_km.y())};
    auto const x1{std::min(view_high_km.x(), grid_high_km.x())};
    auto const y1{std::min(view_high_km.y(), grid_high_km.y())};
    auto const step{(grid_high_km - grid_low_km) /
                    Vector3d{dimensions[0], dimensions[1], dimensions[2]}};
    auto* const list{ImGui::GetWindowDrawList()};
    list->PushClipRect(low, high, true);
    constexpr auto empty_colour{IM_COL32(128, 128, 128, 32)};
    auto last_label_y{std::numeric_limits<float>::max()};
    auto const strength_scale{std::max(std::abs(minimum), std::abs(maximum))};
    auto const slice_spacing{extent.z() / static_cast<double>(sampled_layers.size())};
    for (std::size_t i{}; i < sampled_layers.size(); ++i) {
        auto const layer{sampled_layers[i]};
        if (layer < 0) {
            continue;
        }
        auto const z{view_low_km.z() + (static_cast<double>(i) + 0.5) * slice_spacing};
        for (int column{}; column <= dimensions[0]; ++column) {
            auto const x{grid_low_km.x() + column * step.x()};
            if (x >= x0 && x <= x1) {
                list->AddLine(project(x, y0, z), project(x, y1, z), empty_colour);
            }
        }
        for (int row{}; row <= dimensions[1]; ++row) {
            auto const y{grid_low_km.y() + row * step.y()};
            if (y >= y0 && y <= y1) {
                list->AddLine(project(x0, y, z), project(x1, y, z), empty_colour);
            }
        }
        auto const corner{project(cos_yaw >= 0. ? x1 : x0, sin_yaw >= 0. ? y0 : y1, z)};
        auto const label_y{corner.y - ImGui::GetTextLineHeight() * 0.5f};
        if (label_y >= low.y && label_y + ImGui::GetTextLineHeight() <= high.y &&
            last_label_y - label_y >= ImGui::GetTextLineHeightWithSpacing()) {
            auto const label{std::format("Z {} km", diagnostics_number(z, "{:.2f}"))};
            auto const label_x{
                std::min(corner.x + 5.f, high.x - ImGui::CalcTextSize(label.c_str()).x)};
            list->AddText(
                {label_x, label_y}, ImGui::GetColorU32(ImGuiCol_TextDisabled), label.c_str());
            last_label_y = label_y;
        }
        auto const first_edge{layer_offsets[layer]};
        for (auto const& edge : edges.subspan(first_edge, layer_offsets[layer + 1] - first_edge)) {
            auto const& a{edge.start_km};
            auto const& b{edge.end_km};
            if (std::abs(edge.value) < threshold || std::max(a.x(), b.x()) < x0 ||
                std::min(a.x(), b.x()) > x1 || std::max(a.y(), b.y()) < y0 ||
                std::min(a.y(), b.y()) > y1) {
                continue;
            }
            auto const t{std::clamp((edge.value - minimum) / (maximum - minimum), 0.f, 1.f)};
            auto const strength{std::min(1.f, std::abs(edge.value) / strength_scale)};
            auto colour{edge.team_colour};
            if (colour != 0) {
                colour = ImGui::GetColorU32(colour, t);
            } else {
                auto tint{ImPlot::SampleColormap(t, colormap)};
                tint.w *= 0.18f + 0.82f * std::sqrt(strength);
                colour = ImGui::ColorConvertFloat4ToU32(tint);
            }
            auto const start{
                project(std::clamp<double>(a.x(), x0, x1), std::clamp<double>(a.y(), y0, y1), z)};
            auto const end{
                project(std::clamp<double>(b.x(), x0, x1), std::clamp<double>(b.y(), y0, y1), z)};
            list->AddLine(start, end, colour, 1.3f + strength * 1.5f);
        }
    }
    list->PopClipRect();
}
}
