#pragma once

#include <ioj/diagnostics.h>
#include <ioj/host/messages.h>
#include <ioj/try_numeric_cast.h>

#include <cstdint>
#include <memory_resource>
#include <string>
#include <utility>
#include <vector>

namespace ioj::host {
inline auto append_message_payload(auto& payloads, auto&&... values) -> std::uint16_t {
    auto const index{try_numeric_cast<std::uint16_t>(payloads.size())};
    if (!index) {
        fatal_error("Cannot enqueue message: payload vector exceeds the 16-bit index range");
    }

    payloads.emplace_back(std::forward<decltype(values)>(values)...);
    return *index;
}

struct SettingsApplied {
    PreferenceOperation operation;
    std::string error;
};

struct NativeMessageStorage {
    explicit NativeMessageStorage(std::pmr::memory_resource& memory)
        : order{&memory}
        , initializations{&memory}
        , frames{&memory}
        , preferences{&memory}
        , viewports{&memory}
        , activations{&memory} {}
    auto with_columns(this auto& self, auto operation) {
        return operation(self.order,
                         self.initializations,
                         self.frames,
                         self.preferences,
                         self.viewports,
                         self.activations);
    }
    std::pmr::vector<NativeMessageHandle> order;
    std::pmr::vector<LevelInitialization> initializations;
    std::pmr::vector<LevelPresentation> frames;
    std::pmr::vector<ApplySettings> preferences;
    std::pmr::vector<ViewportUpdate> viewports;
    std::pmr::vector<WindowActivation> activations;
};
struct UnrealMessageStorage {
    explicit UnrealMessageStorage(std::pmr::memory_resource& memory)
        : order{&memory}
        , settings_results{&memory}
        , level_results{&memory}
        , viewport_results{&memory} {}

    auto with_columns(this auto& self, auto operation) {
        return operation(
            self.order, self.settings_results, self.level_results, self.viewport_results);
    }
    std::pmr::vector<UnrealMessageHandle> order;
    std::pmr::vector<SettingsApplied> settings_results;
    std::pmr::vector<std::string> level_results;
    std::pmr::vector<ViewportResult> viewport_results;
};
}
