#include "SpaceGame/UnrealToIojMessages.h"

#include <ioj/host/game_host_api.h>
#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>
#include <SpaceGame/presentation/LevelPresentationActor.h>

#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
#include "SpaceGameViewportClient.h"
#include <ioj/profiling/scope.h>
#include <SpaceGame/settings/GameVideoSettings.h>

#include <SandboxCoreEngine/strings.h>

#include <CoreGlobals.h>
#include <Engine/Engine.h>
#include <Engine/GameViewportClient.h>
#include <Engine/World.h>
#include <Framework/Application/SlateApplication.h>
#include <GenericPlatform/GenericWindow.h>
#include <Kismet/GameplayStatics.h>
#include <Misc/ScopeExit.h>
#include <Slate/SceneViewport.h>
#include <UnrealEngine.h>
#include <UObject/WeakObjectPtrTemplates.h>
#include <Widgets/SWindow.h>

#define UELIBRARY_DLL_EXPORT
#include <UELibraryAPI.h>
#undef UELIBRARY_DLL_EXPORT
#endif

namespace ioj {
auto unreal_to_ioj_messages() -> host::UnrealToIojMessages& {
    static host::UnrealToIojMessages replies;
    return replies;
}

auto host::UnrealToIojMessages::has_level_in(UWorld const& world) const -> bool {
    return IsValid(level_world_) && level_world_->GetWorld() == &world && level_world_->has_level();
}

void host::UnrealToIojMessages::draw_overlay(UWorld const& world,
                                             FCanvas& canvas,
                                             TObjectPtr<UTextureRenderTarget2D>& output) const {
    if (has_level_in(world)) {
        level_world_->draw_overlay(canvas, output);
    }
}

#if !UE_BUILD_SHIPPING
void host::UnrealToIojMessages::apply_space_dust_debug_preset(UWorld const& world,
                                                              FStringView preset) const {
    if (has_level_in(world)) {
        level_world_->apply_space_dust_debug_preset(preset);
    }
}
#endif

#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
void host::UnrealToIojMessages::level_world_ready(ALevelPresentationActor& actor) {
    check(!level_world_);
    level_world_ = &actor;
    send(UnrealToIojMessageKind::LevelWorldReady);
}
void host::UnrealToIojMessages::release_world(ALevelPresentationActor& actor) {
    if (level_world_ == &actor) {
        level_world_ = nullptr;
        send(UnrealToIojMessageKind::LevelWorldReleased);
    }
}
void host::UnrealToIojMessages::receive(host::IojToUnrealMessagesView const& messages) {
    auto* const viewport{GEngine ? GEngine->GameViewport.Get() : nullptr};
    auto* const world{viewport ? viewport->GetWorld() : nullptr};
    for (auto const [kind, index] : messages.order) {
        using enum host::IojToUnrealMessageKind;
        switch (kind) {
            case OpenLevel:
                UGameplayStatics::OpenLevel(world, TEXT("/SpaceGame/Levels/GameRuntime"));
                break;
            case InitializeLevel: {
                auto const& init{messages.initializations[index]};
                if (!level_world_) {
                    level_initialized("Level world was released before initialization");
                    break;
                }

                auto result{level_world_->initialize_level(init.level, init.frame)};
                if (!result) {
                    auto const message{FString::Printf(TEXT("Failed to load '%s':\n%s"),
                                                       *to_fstring(init.level.setup.source_path),
                                                       *result.error())};
                    UE_LOG(LogTemp, Error, TEXT("%s"), *message);
                    level_world_->release_level();
                    level_initialized(to_string(message));
                } else {
                    level_initialized({});
                }

                break;
            }
            case Frame: {
                if (level_world_ && level_world_->has_level()) {
                    auto const& frame{messages.frames[index]};
                    level_world_->present_level(frame.seconds, frame.frame);
                }
                break;
            }
            case Finish: {
                if (level_world_ && level_world_->has_level()) {
                    level_world_->release_level();
                }
                break;
            }
            case ApplySettings: {
                auto const& edit{messages.preferences[index]};
                auto const result{FGameVideoSettings{}.apply_quality(edit.values)};
                if (result) {
                    settings_applied(edit.operation, {});
                } else {
                    settings_applied(edit.operation, result.error());
                }

                break;
            }
            case Viewport: {
                auto const& update{messages.viewports[index]};
                viewport_applied({synchronize_viewport(update)});
                break;
            }
            case Activation: {
                auto const& event{messages.activations[index]};
                UELibrary_WndProc(
                    static_cast<HWND>(event.window), event.message, event.wp, event.lp);
                break;
            }
        }
    }
}
auto host::UnrealToIojMessages::synchronize_viewport(ViewportUpdate const& update) -> bool {
    auto const [width, height]{update.size};
    auto& client{*GEngine->GameViewport};
    auto const window{client.GetWindow().ToSharedRef()};
    auto const native_window{window->GetNativeWindow().ToSharedRef()};
    auto* viewport{client.GetGameViewport()};
    auto& slate{FSlateApplication::Get()};

    GUELibraryOverrideSettings.WindowWidth = width;
    GUELibraryOverrideSettings.WindowHeight = height;
    GSystemResolution.ResX = width;
    GSystemResolution.ResY = height;

    native_window->ReshapeWindow(update.x, update.y, width, height);
    slate.OnMovedWindow(native_window, update.x, update.y);
    slate.OnSizeChanged(native_window, width, height);
    if (viewport && viewport->GetSizeXY() != FIntPoint{width, height}) {
        viewport->SetViewportSize(width, height);
        window->SetViewportSizeDrivenByWindow(true);
    }

    if (update.operation == ViewportOperation::Show) {
        slate.UsePlatformCursorForCursorUser(false);
        client.SetIgnoreInput(true);
        slate.ProcessApplicationActivationEvent(native_window->IsForegroundWindow());
    }

    auto const measured{window->GetSizeInScreen()};
    return measured.X == width && measured.Y == height && viewport &&
           viewport->GetSizeXY() == FIntPoint{width, height};
}
namespace {
void report_engine_status(host::UnrealToIojMessages& replies) {
    if (GIsCriticalError) {
        replies.critical_error();
    } else if (IsEngineExitRequested()) {
        replies.exit_requested();
    }
}
}
int IojGame_Start(void* instance,
                  void* window,
                  wchar_t const* arguments,
                  host::IojToUnrealMessagesView const& ioj_to_unreal,
                  host::UnrealToIojMessagesView& unreal_to_ioj) {
    auto& replies{unreal_to_ioj_messages()};
    replies.clear();
    replies.receive(ioj_to_unreal);
    auto const status{
        UELibrary_InitW(static_cast<HINSTANCE>(instance), static_cast<HWND>(window), arguments)};
    report_engine_status(replies);
    unreal_to_ioj = replies.view();
    return status;
}
int IojGame_Tick(host::IojToUnrealMessagesView const& ioj_to_unreal,
                 host::UnrealToIojMessagesView& unreal_to_ioj) {
    auto& replies{unreal_to_ioj_messages()};
    replies.clear();

    TWeakObjectPtr<USpaceGameViewportClient> const viewport{
        Cast<USpaceGameViewportClient>(GEngine ? GEngine->GameViewport.Get() : nullptr)};
    if (auto* client{viewport.Get()}) {
        client->submit_menu(ioj_to_unreal.menu);
    }
    ON_SCOPE_EXIT {
        if (auto* client{viewport.Get()}) {
            client->submit_menu(nullptr);
        }
    };

    {
        IOJ_PROFILE_SCOPE("IojGame_Tick::receive");
        replies.receive(ioj_to_unreal);
    }

    int status{};
    {
        IOJ_PROFILE_SCOPE("IojGame_Tick::engine_tick");
        status = UELibrary_Tick();
    }

    report_engine_status(replies);
    unreal_to_ioj = replies.view();
    return status;
}
int IojGame_Shutdown(host::IojToUnrealMessagesView const& ioj_to_unreal,
                     host::UnrealToIojMessagesView& unreal_to_ioj) {
    auto& replies{unreal_to_ioj_messages()};
    replies.clear();
    replies.receive(ioj_to_unreal);
    auto const status{UELibrary_Shutdown()};
    report_engine_status(replies);
    unreal_to_ioj = replies.view();
    return status;
}
#endif
}
