#pragma once

#include <ioj/diagnostics.h>
#include <ioj/host/messages.h>
#include <ioj/try_numeric_cast.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <string>
#include <utility>

namespace ioj::host {
inline auto append_message_payload(auto& payloads, auto&&... values) -> std::uint16_t {
    auto const index{try_numeric_cast<std::uint16_t>(payloads.size())};
    if (!index) {
        fatal_error("Cannot enqueue message: payload column exceeds the 16-bit index range");
    }

    payloads.emplace_back(std::forward<decltype(values)>(values)...);
    return *index;
}

struct SettingsApplied {
    PreferenceOperation operation;
    std::string error;
};

struct NativeMessageStorage {
    auto with_columns(this auto& self, auto operation) {
        return operation(self.order,
                         self.initializations,
                         self.frames,
                         self.preferences,
                         self.viewports,
                         self.activations);
    }
    VirtualArray<NativeMessageHandle> order;
    VirtualArray<LevelInitialization> initializations;
    VirtualArray<LevelPresentation> frames;
    VirtualArray<ApplySettings> preferences;
    VirtualArray<ViewportUpdate> viewports;
    VirtualArray<WindowActivation> activations;
};
struct UnrealMessageStorage {
    auto with_columns(this auto& self, auto operation) {
        return operation(
            self.order, self.settings_results, self.level_results, self.viewport_results);
    }
    VirtualArray<UnrealMessageHandle> order;
    VirtualArray<SettingsApplied> settings_results;
    VirtualArray<std::string> level_results;
    VirtualArray<ViewportResult> viewport_results;
};
}
