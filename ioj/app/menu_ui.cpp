#include "app/menu_ui.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ioj {
namespace {
using host::MenuTriangle;
using host::MenuVertex;

void empty_window(char const* title, ImVec2 size) {
    ImGui::SetNextWindowPos({size.x * 0.5f, size.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(size.x, 400.f), std::min(size.y, 240.f)});
    ImGui::Begin(title,
                 nullptr,
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
    ImGui::End();
}

void main_menu(ImVec2 size) {
    empty_window("Main Menu", size);
}

void pause_menu(ImVec2 size) {
    empty_window("Pause", size);
}

auto vertex(ImDrawVert const& source) -> MenuVertex {
    auto channel = [&](int shift) { return static_cast<std::uint8_t>(source.col >> shift); };
    return {source.pos.x,
            source.pos.y,
            source.uv.x,
            source.uv.y,
            {channel(IM_COL32_R_SHIFT),
             channel(IM_COL32_G_SHIFT),
             channel(IM_COL32_B_SHIFT),
             channel(IM_COL32_A_SHIFT)}};
}

auto interpolate(MenuVertex const& a, MenuVertex const& b, float t) -> MenuVertex {
    MenuVertex result{std::lerp(a.x, b.x, t),
                      std::lerp(a.y, b.y, t),
                      std::lerp(a.u, b.u, t),
                      std::lerp(a.v, b.v, t),
                      {}};
    for (std::size_t i{}; i < result.rgba.size(); ++i) {
        result.rgba[i] = static_cast<std::uint8_t>(
            std::lerp(static_cast<float>(a.rgba[i]), static_cast<float>(b.rgba[i]), t));
    }
    return result;
}

// Each of the four clip edges can add at most one vertex to the triangle.
using Polygon = std::array<MenuVertex, 7>;

auto clip(std::span<MenuVertex const> input, Polygon& output, auto distance)
    -> std::span<MenuVertex const> {
    if (input.empty()) {
        return {};
    }
    std::size_t count{};
    auto previous{input.back()};
    auto from{distance(previous)};
    for (auto const& current : input) {
        auto const to{distance(current)};
        if ((from < 0.f) != (to < 0.f)) {
            output[count++] = interpolate(previous, current, from / (from - to));
        }
        if (to >= 0.f) {
            output[count++] = current;
        }
        previous = current;
        from = to;
    }
    return {output.data(), count};
}

void append_triangle(std::vector<MenuTriangle>& triangles,
                     MenuTriangle const& triangle,
                     ImVec4 rect) {
    if (std::ranges::all_of(triangle, [rect](MenuVertex const& v) {
            return v.x >= rect.x && v.y >= rect.y && v.x <= rect.z && v.y <= rect.w;
        })) {
        triangles.push_back(triangle);
        return;
    }

    Polygon a;
    Polygon b;
    auto polygon{clip(triangle, a, [rect](MenuVertex const& v) { return v.x - rect.x; })};
    polygon = clip(polygon, b, [rect](MenuVertex const& v) { return v.y - rect.y; });
    polygon = clip(polygon, a, [rect](MenuVertex const& v) { return rect.z - v.x; });
    polygon = clip(polygon, b, [rect](MenuVertex const& v) { return rect.w - v.y; });
    auto const count{polygon.size()};
    for (std::size_t i{2}; i < count; ++i) {
        triangles.push_back({polygon[0], polygon[i - 1], polygon[i]});
    }
}

void collect_triangles(ImDrawData const& data, std::vector<MenuTriangle>& triangles) {
    triangles.reserve(static_cast<std::size_t>(data.TotalIdxCount) / 3);
    for (auto const* list : data.CmdLists) {
        for (auto const& command : list->CmdBuffer) {
            assert(!command.UserCallback && command.GetTexID() == 1);
            auto const* indices{list->IdxBuffer.Data + command.IdxOffset};
            auto const* vertices{list->VtxBuffer.Data + command.VtxOffset};
            auto const count{command.ElemCount};
            for (unsigned i{}; i < count; i += 3) {
                append_triangle(triangles,
                                {vertex(vertices[indices[i]]),
                                 vertex(vertices[indices[i + 1]]),
                                 vertex(vertices[indices[i + 2]])},
                                command.ClipRect);
            }
        }
    }
}
}

void MenuUi::DestroyContext::operator()(ImGuiContext* context) const {
    ImGui::DestroyContext(context);
}

auto MenuUi::draw(MenuScreen screen, ScreenResolution size) -> host::MenuFrame {
    triangles_.clear();
    if ((screen != MenuScreen::Main && screen != MenuScreen::Pause) || size.width <= 0 ||
        size.height <= 0) {
        previous_frame_ = {};
        return {};
    }

    if (!context_) {
        IMGUI_CHECKVERSION();
        context_.reset(ImGui::CreateContext());
        ImGui::SetCurrentContext(context_.get());
        auto& io{ImGui::GetIO()};
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui::GetStyle().WindowMinSize = {1.f, 1.f};
        ImGui::GetStyle().DisplayWindowPadding = {0.f, 0.f};
    }
    ImGui::SetCurrentContext(context_.get());
    auto& io{ImGui::GetIO()};
    io.DisplaySize = {static_cast<float>(size.width), static_cast<float>(size.height)};
    auto const now{std::chrono::steady_clock::now()};
    io.DeltaTime =
        previous_frame_ == std::chrono::steady_clock::time_point{}
            ? 1.f / 60.f
            : std::max(0.000001f, std::chrono::duration<float>{now - previous_frame_}.count());
    previous_frame_ = now;

    unsigned char* pixels{};
    int width{};
    int height{};
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(ImTextureID{1});

    ImGui::NewFrame();
    if (screen == MenuScreen::Main) {
        main_menu(io.DisplaySize);
    } else {
        pause_menu(io.DisplaySize);
    }
    ImGui::Render();
    collect_triangles(*ImGui::GetDrawData(), triangles_);
    return {triangles_, {pixels, static_cast<std::size_t>(width) * height * 4}, width, height};
}
}
