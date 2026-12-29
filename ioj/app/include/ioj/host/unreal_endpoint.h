#pragma once

#include <ioj/host/message_storage.h>
#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>

#include <memory_resource>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
namespace ioj {
class ALevelPresentationActor;
}
namespace ioj::host {
struct UnrealEndpoint {
    explicit UnrealEndpoint(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : outgoing_{memory}
        , views_{memory} {}
    void level_world_ready(ALevelPresentationActor& actor);
    void release_world(ALevelPresentationActor& actor);
    void receive(NativeMessages const& messages);
    void clear() {
        views_.clear();
        outgoing_.with_columns([](auto&... columns) { (columns.clear(), ...); });
    }
    auto messages() -> UnrealMessages {
        return outgoing_.with_columns([this](auto const&... columns) -> UnrealMessages {
            return {views_.column(columns)...};
        });
    }
    void viewport_applied(ViewportResult value) {
        append(UnrealMessageKind::ViewportApplied, outgoing_.viewport_results, value);
    }
    void settings_applied(SettingsApplied&& value) {
        append(UnrealMessageKind::Applied, outgoing_.settings_results, std::move(value));
    }
    void level_initialized(std::string&& value) {
        append(UnrealMessageKind::LevelInitialized, outgoing_.level_results, std::move(value));
    }
    void critical_error() { send(UnrealMessageKind::CriticalError); }
    void exit_requested() { send(UnrealMessageKind::ExitRequested); }

  private:
    void send(UnrealMessageKind kind) { outgoing_.order.push_back({.kind = kind, .index = 0}); }
    static auto synchronize_viewport(ViewportUpdate const& update) -> bool;
    void append(UnrealMessageKind kind, auto& payloads, auto&& value) {
        auto const index{append_message_payload(payloads, std::forward<decltype(value)>(value))};
        outgoing_.order.push_back({.kind = kind, .index = index});
    }

    UnrealMessageStorage outgoing_;
    MessageViews views_;
    ALevelPresentationActor* level_world_{};
};
}
