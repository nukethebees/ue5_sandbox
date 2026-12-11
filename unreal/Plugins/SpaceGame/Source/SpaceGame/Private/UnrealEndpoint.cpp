#include "SpaceGame/UnrealEndpoint.h"

#include "input/HostInput.h"
#include <ioj/host/game_host_api.h>

#include <sbx/memory_resource.h>

#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
#include <SpaceGame/settings/GameVideoSettings.h>
#include <SpaceGame/ships/player/SpaceGamePlayerController.h>
#include <SpaceGame/simulation/TestBatchOrchestrator.h>
#include <SpaceGame/ui/main_menu/LevelSelectWidget.h>
#include <SpaceGame/ui/main_menu/MainMenuWidget.h>
#include <SpaceGame/ui/save_game/SaveGameViewerWidget.h>
#include <SpaceGamePresentation/audio/GameAudio.h>
#include <SpaceGamePresentation/presentation/widgets/BenchmarkHudWidget.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCore/TraceScope.h>
#include <SandboxCoreEngine/strings.h>

#include <Camera/CameraActor.h>
#include <Engine/Engine.h>
#include <Engine/GameInstance.h>
#include <Engine/GameViewportClient.h>
#include <Engine/World.h>
#include <HAL/IConsoleManager.h>
#include <Kismet/GameplayStatics.h>
#include <Misc/App.h>
#include <Misc/MessageDialog.h>
#include <ProfilingDebugging/TraceAuxiliary.h>
#include <UnrealEngine.h>

#include <algorithm>
#define UELIBRARY_DLL_EXPORT
#include <UELibraryAPI.h>
#undef UELIBRARY_DLL_EXPORT
#endif

namespace ioj {
auto unreal_endpoint() -> host::UnrealEndpoint& {
    static host::UnrealEndpoint endpoint{*sbx::memory::mimalloc_resource()};
    return endpoint;
}
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
namespace {
#if !UE_BUILD_SHIPPING
FAutoConsoleCommand reset_profile_command{
    TEXT("spacegame_reset_test_profile"),
    TEXT("Replaces the dedicated Test Profile and activates it."),
    FConsoleCommandDelegate::CreateLambda([] { unreal_endpoint().reset_test_profile(); })};
#endif

auto apply_preferences(host::ApplySettings const& edit) -> std::string {
    if (edit.category == GameSettingCategory::Video) {
        if (auto result{FGameVideoSettings{}.apply_quality(edit.values.video)}; !result) {
            return result.error();
        }
    } else if (edit.category == GameSettingCategory::Audio) {
        auto* audio{
            GEngine->GameViewport->GetWorld()->GetGameInstance()->GetSubsystem<UGameAudio>()};
        check(audio);
        audio->set_master_volume(edit.values.audio.master_volume);
        audio->set_music_volume(edit.values.audio.music_volume);
        audio->set_sfx_volume(edit.values.audio.sfx_volume);
        audio->set_ui_volume(edit.values.audio.ui_volume);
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
    SANDBOX_PROFILE_SCOPE("UE messages");
    auto* const viewport{GEngine ? GEngine->GameViewport.Get() : nullptr};
    auto* const world{viewport ? viewport->GetWorld() : nullptr};
    auto* const player{world ? Cast<ASpaceGamePlayerController>(world->GetFirstPlayerController())
                             : nullptr};
    for (auto const [kind, index] : messages.order) {
        using enum host::NativeMessageKind;
        switch (kind) {
            case Key:
                host::present_input(messages.keys[index]);
                break;
            case Text:
                host::present_input(messages.texts[index]);
                break;
            case Pointer: {
                auto const& pointer{messages.pointers[index]};
#if !UE_BUILD_SHIPPING
                if (player && player->is_observer_movement_enabled() && pointer.is_left_press()) {
                    FVector origin;
                    FVector direction;
                    if (player->DeprojectScreenPositionToWorld(
                            pointer.x, pointer.y, origin, direction)) {
                        FVector adjacent_origin;
                        FVector adjacent_direction;
                        float const tolerance{
                            player->DeprojectScreenPositionToWorld(
                                pointer.x + 4.f, pointer.y, adjacent_origin, adjacent_direction)
                                ? static_cast<float>((adjacent_direction - direction).Size())
                                : 0.f};
                        append(UnrealMessageKind::ObserverPick,
                               outgoing_.observer_picks,
                               ObserverPickRay{Vector3f{origin}, Vector3f{direction}, tolerance});
                    }
                }
#endif
                host::present_input(pointer);
                break;
            }
            case Menu: {
                auto const& message{messages.menus[index]};
                menu_ = message.state.copy();
                if (player) {
                    player->present_menu(message);
                }
                break;
            }
            case OpenPause:
                if (!player || !player->open_pause()) {
                    send(UnrealMessageKind::PausePresentationFailed);
                }
                break;
            case ClosePause:
                if (!player || !player->close_pause(messages.resume_contexts[index])) {
                    send(UnrealMessageKind::PausePresentationFailed);
                }
                break;
            case Benchmark:
                if (auto* hud{player->get_benchmark_hud()}) {
                    hud->select_button(messages.benchmark_selections[index]);
                }
                break;
            case Viewer: {
                auto const& step{messages.viewer_steps[index]};
                player->present_viewer_motion(step.motion, step.seconds);
                break;
            }
            case Steering: {
                TOptional<FVector2D> position;
                if (auto direction{messages.steering[index]}) {
                    position.Emplace(direction->x(), direction->y());
                }
                player->present_steering(position);
                break;
            }
            case Keyboard:
                std::ranges::copy(messages.keyboards[index].names, keyboard_.names.begin());
                break;
            case Capabilities:
                capabilities_ = messages.capabilities[index].copy();
                break;
            case Settings: {
                auto const& update{messages.settings[index]};
                settings_ = update.values;
                resolutions_.assign(update.resolutions.begin(), update.resolutions.end());
                break;
            }
            case Catalog:
                if (auto* main{player ? player->main_menu() : nullptr}) {
                    if (auto* widget{main->level_select()}) {
                        widget->present_catalog(messages.catalogs[index]);
                        menu_error_.clear();
                    }
                }
                break;
            case Profiles:
                if (auto* main{player ? player->main_menu() : nullptr}) {
                    if (auto* widget{main->save_game_viewer()}) {
                        widget->present_profiles(messages.profiles[index]);
                    }
                }
                break;
            case ProfileResult:
                if (auto* main{player ? player->main_menu() : nullptr}) {
                    if (auto* widget{main->save_game_viewer()}) {
                        widget->show_create_result(messages.profile_results[index]);
                    }
                }
                break;
            case OpenMenu:
                menu_error_ = messages.errors[index];
                UGameplayStatics::OpenLevel(world, TEXT("/SpaceGame/Levels/MainMenu"));
                break;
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
                } else if (auto* hud{player->get_benchmark_hud()}) {
                    hud->present_status(init.frame.status);
                }
                level_initialized(std::move(error));
                break;
            }
            case Frame: {
                auto const& frame{messages.frames[index]};
                auto const& previous{level_world_->status()};
                auto const& status{frame.frame.status};
                if (previous.state != status.state ||
                    previous.ticks_remaining != status.ticks_remaining) {
                    if (auto* hud{player->get_benchmark_hud()}) {
                        hud->present_status(status);
                    }
                }
                level_world_->present_level(frame.seconds, frame.frame);
#if !UE_BUILD_SHIPPING
                if (!frame.frame.player && player) {
                    if (auto* camera{Cast<ACameraActor>(player->GetViewTarget())}) {
                        append(UnrealMessageKind::ObserverCameraPosition,
                               outgoing_.observer_camera_positions,
                               Vector3d{camera->GetActorLocation()});
                    }
                }
#endif
                break;
            }
            case Finish: {
                auto const& result{messages.completions[index]};
                if (level_world_ && level_world_->has_level()) {
                    level_world_->finish_level(result);
                }
                break;
            }
            case ApplySettings: {
                auto const& edit{messages.preferences[index]};
                settings_applied({edit.operation, edit.category, apply_preferences(edit)});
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
            case Error: {
                auto const message{FText::FromString(to_fstring(messages.errors[index]))};
                UE_LOG(LogTemp, Error, TEXT("%s"), *message.ToString());
                if (!FApp::IsUnattended() && !GIsAutomationTesting) {
                    FMessageDialog::Open(EAppMsgType::Ok, message);
                }
                break;
            }
        }
    }
}
namespace {
// The delegates bracket work inside UELibrary_Tick. Register once for the hosted viewport.
struct FHostedFrameTrace {
    void bind(UGameViewportClient& client) {
        if (!world_site.available()) {
            return;
        }
        viewport = &client;
        world_begin =
            FWorldDelegates::OnWorldTickStart.AddLambda([this](UWorld* world, ELevelTick, float) {
                if (viewport.IsValid() && viewport->GetWorld() == world) {
                    world_scope.Emplace(world_site);
                }
            });
        world_end =
            FWorldDelegates::OnWorldTickEnd.AddLambda([this](UWorld* world, ELevelTick, float) {
                if (viewport.IsValid() && viewport->GetWorld() == world) {
                    world_scope.Reset();
                }
            });
        draw_begin = client.OnBeginDraw().AddLambda([this] {
            if (viewport->GetWorld()) {
                draw_scope.Emplace(draw_site);
            }
        });
        draw_end = client.OnEndDraw().AddLambda([this] { draw_scope.Reset(); });
    }

    void unbind() {
        FWorldDelegates::OnWorldTickStart.Remove(world_begin);
        FWorldDelegates::OnWorldTickEnd.Remove(world_end);
        if (viewport.IsValid()) {
            viewport->OnBeginDraw().Remove(draw_begin);
            viewport->OnEndDraw().Remove(draw_end);
        }
    }

    FSandboxTraceSite world_site{"UE world tick", "UWorld::Tick", __FILE__, __LINE__};
    FSandboxTraceSite draw_site{
        "UE viewport draw", "UGameViewportClient::Draw", __FILE__, __LINE__};
    TOptional<FSandboxTraceScope> world_scope;
    TOptional<FSandboxTraceScope> draw_scope;
    TWeakObjectPtr<UGameViewportClient> viewport;
    FDelegateHandle world_begin;
    FDelegateHandle world_end;
    FDelegateHandle draw_begin;
    FDelegateHandle draw_end;
};

FHostedFrameTrace& hosted_frame_trace() {
    static FHostedFrameTrace trace;
    return trace;
}

void report_engine_status(host::UnrealEndpoint& endpoint) {
    if (GIsCriticalError) {
        endpoint.critical_error();
    } else if (IsEngineExitRequested()) {
        endpoint.exit_requested();
    }
}
}
int IojPlayer_Start(void* instance,
                    void* window,
                    wchar_t const* arguments,
                    host::NativeMessages const& native,
                    host::UnrealMessages& unreal) {
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();
    endpoint.receive(native);
    auto const status{
        UELibrary_InitW(static_cast<HINSTANCE>(instance), static_cast<HWND>(window), arguments)};
    if (status == 0 && GEngine && GEngine->GameViewport) {
        hosted_frame_trace().bind(*GEngine->GameViewport);
    }
    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
int IojPlayer_Tick(host::NativeMessages const& native, host::UnrealMessages& unreal) {
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();
    {
        SANDBOX_PROFILE_SCOPE("IojPlayer_Tick::receive");
        endpoint.receive(native);
    }

    int status{};
    {
        SANDBOX_PROFILE_SCOPE("IojPlayer_Tick::engine_tick");
        status = UELibrary_Tick();
    }

    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
int IojPlayer_Shutdown(host::NativeMessages const& native, host::UnrealMessages& unreal) {
    hosted_frame_trace().unbind();
    auto& endpoint{unreal_endpoint()};
    endpoint.clear();
    endpoint.receive(native);
#if UE_TRACE_ENABLED
    // The host's main thread releases its CPU trace buffer after UELibrary shuts down tracing.
    FTraceAuxiliary::DisableChannels(TEXT("cpu"));
#endif
    auto const status{UELibrary_Shutdown()};
    report_engine_status(endpoint);
    unreal = endpoint.messages();
    return status;
}
#endif
}
