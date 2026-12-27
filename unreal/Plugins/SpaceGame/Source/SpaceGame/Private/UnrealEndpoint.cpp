#include "SpaceGame/UnrealEndpoint.h"

#include <ioj/host/game_host_api.h>

#include <memory_resource>

#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
#include "SpaceGameViewportClient.h"
#include <ioj/presentation/observer_camera.h>
#include <SpaceGame/settings/GameVideoSettings.h>
#include <SpaceGame/simulation/TestBatchOrchestrator.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/TransformConversion.h>

#include <Camera/CameraActor.h>
#include <CoreGlobals.h>
#include <Engine/Engine.h>
#include <Engine/GameInstance.h>
#include <Engine/GameViewportClient.h>
#include <Engine/World.h>
#include <Framework/Application/SlateApplication.h>
#include <GameFramework/PlayerController.h>
#include <GenericPlatform/GenericWindow.h>
#include <Kismet/GameplayStatics.h>
#include <Misc/ScopeExit.h>
#include <Slate/SceneViewport.h>
#include <UnrealEngine.h>
#include <UObject/WeakObjectPtrTemplates.h>
#include <Widgets/SWindow.h>

#include <algorithm>
#define UELIBRARY_DLL_EXPORT
#include <UELibraryAPI.h>
#undef UELIBRARY_DLL_EXPORT
#endif

namespace ioj {
auto unreal_endpoint() -> host::UnrealEndpoint& {
    static host::UnrealEndpoint endpoint{*std::pmr::new_delete_resource()};
    return endpoint;
}
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
namespace {
auto apply_preferences(host::ApplySettings const& edit) -> std::string {
    if (auto result{FGameVideoSettings{}.apply_quality(edit.values)}; !result) {
        return result.error();
    }
    return {};
}
}
void host::UnrealEndpoint::level_world_ready(ATestBatchOrchestrator& actor) {
    check(!level_world_);
    level_world_ = &actor;
    send(UnrealMessageKind::LevelWorldReady);
}
void host::UnrealEndpoint::release_world(ATestBatchOrchestrator& actor) {
    if (level_world_ == &actor) {
        level_world_ = nullptr;
        send(UnrealMessageKind::LevelWorldReleased);
    }
}
void host::UnrealEndpoint::receive(host::NativeMessages const& messages) {
    auto* const viewport{GEngine ? GEngine->GameViewport.Get() : nullptr};
    auto* const world{viewport ? viewport->GetWorld() : nullptr};
    for (auto const [kind, index] : messages.order) {
        using enum host::NativeMessageKind;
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
                std::string error;
                if (!result) {
                    auto const message{
                        result.error().format(to_fstring(init.level.setup.source_path))};
                    UE_LOG(LogTemp, Error, TEXT("%s"), *message);
                    level_world_->release_level();
                    error = to_string(message);
                }
                level_initialized(std::move(error));
                break;
            }
            case Frame: {
                auto const& frame{messages.frames[index]};
                if (frame.frame.camera) {
                    auto* const controller{world->GetFirstPlayerController()};
                    if (auto* camera{Cast<ACameraActor>(controller->GetViewTarget())}) {
                        camera->SetActorTransform(to_unreal(frame.frame.camera->transform));
                    }
                }
                level_world_->present_level(frame.seconds, frame.frame);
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
                settings_applied({edit.operation, apply_preferences(edit)});
                break;
            }
            case Viewport: {
                auto const& update{messages.viewports[index]};
                viewport_applied({update.operation, synchronize_viewport(update)});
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
auto host::UnrealEndpoint::synchronize_viewport(ViewportUpdate const& update) -> bool {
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
void report_engine_status(host::UnrealEndpoint& endpoint) {
    if (GIsCriticalError) {
        endpoint.critical_error();
    } else if (IsEngineExitRequested()) {
        endpoint.exit_requested();
    }
}
}
int IojGame_Start(void* instance,
                  void* window,
                  wchar_t const* arguments,
                  host::NativeMessages const& native,
                  host::UnrealMessages& unreal) {
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();
    endpoint.receive(native);
    auto const status{
        UELibrary_InitW(static_cast<HINSTANCE>(instance), static_cast<HWND>(window), arguments)};
    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
int IojGame_Tick(host::NativeMessages const& native, host::UnrealMessages& unreal) {
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();

    TWeakObjectPtr<USpaceGameViewportClient> const viewport{
        Cast<USpaceGameViewportClient>(GEngine ? GEngine->GameViewport.Get() : nullptr)};
    if (auto* client{viewport.Get()}) {
        client->submit_menu(native.menu);
    }
    ON_SCOPE_EXIT {
        if (auto* client{viewport.Get()}) {
            client->submit_menu(nullptr);
        }
    };

    {
        SANDBOX_PROFILE_SCOPE("IojGame_Tick::receive");
        endpoint.receive(native);
    }

    int status{};
    {
        SANDBOX_PROFILE_SCOPE("IojGame_Tick::engine_tick");
        status = UELibrary_Tick();
    }

    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
int IojGame_Shutdown(host::NativeMessages const& native, host::UnrealMessages& unreal) {
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();
    endpoint.receive(native);
    auto const status{UELibrary_Shutdown()};
    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
#endif
}
