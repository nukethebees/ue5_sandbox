#pragma once

#include <ioj/host/messages.h>
#include <ioj/index_span.h>

#include <span>
#include <string_view>

struct ImDrawData;

namespace ioj::host {
struct MessagesFromIojToUnrealView {
    std::span<MessageFromIojToUnrealHandle const> order;
    std::span<LevelInitialization const> initializations;
    std::span<LevelPresentation const> frames;
    std::span<ApplySettings const> preferences;
    std::span<ViewportUpdate const> viewports;
    std::span<WindowActivation const> activations;
    // Borrowed from the native ImGui context for this host tick only.
    ImDrawData* menu{};
};

struct MessagesFromUnrealToIojView {
    auto string(IndexSpan range) const noexcept -> std::string_view {
        if (range.is_empty()) {
            return {};
        }

        return {characters.data() + range.offset, range.count};
    }

    std::span<MessageFromUnrealToIojHandle const> order;
    std::span<SettingsApplied const> settings_results;
    std::span<IndexSpan const> level_results;
    std::span<ViewportResult const> viewport_results;
    std::span<char const> characters;
};

inline auto make_view(MessagesFromIojToUnreal const& messages, ImDrawData* menu = nullptr) noexcept
    -> MessagesFromIojToUnrealView {
    return {
        messages.order,
        messages.initializations,
        messages.frames,
        messages.preferences,
        messages.viewports,
        messages.activations,
        menu,
    };
}

inline auto make_view(MessagesFromUnrealToIoj const& messages) noexcept
    -> MessagesFromUnrealToIojView {
    return {
        messages.order,
        messages.settings_results,
        messages.level_results,
        messages.viewport_results,
        messages.characters,
    };
}
}
