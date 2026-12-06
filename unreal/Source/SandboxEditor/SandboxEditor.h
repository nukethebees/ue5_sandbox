#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AsyncTaskNotification.h"
#include "Modules/ModuleManager.h"
#include "Templates/Function.h"

class AActor;
class IInputProcessor;
class FObjectPreSaveContext;
struct FPropertyChangedEvent;
class UWorld;
class FTransactionObjectEvent;

namespace ioj::levels {
struct ObserverView;
}

class SANDBOXEDITOR_API FSandboxEditorModule : public IModuleInterface {
  public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;
  private:
    enum class LevelAction { Play, View, RefreshAndPlay };

    void register_menu_extensions();
    void register_placement_focus();
    void unregister_placement_focus();
    void register_actor_events();
    void on_actor_added(AActor* actor);
    void on_actors_placed(UObject* asset, TArray<AActor*> const& actors);
    void on_actors_pasted(TArray<AActor*> const& actors);
    void on_map_opened(FString const& filename, bool as_template);
    void on_actor_changed(AActor* actor);
    void on_movement_finished(UObject& object);
    void on_property_changed(UObject* object, FPropertyChangedEvent& change);
    void on_transacted(UObject* object, FTransactionObjectEvent const& change);
    void on_pre_save_world(UWorld* world, FObjectPreSaveContext context);
    void play_level(LevelAction action);
    void refresh_game_assets(FString launch_after_refresh);
    void launch_level(FString const& level, ioj::levels::ObserverView const* view = nullptr);
    bool poll_players(float delta_seconds);
    bool can_play_level() const;
    bool can_refresh_assets() const;
    bool can_view_level() const;
    bool poll_refresh(float delta_seconds);

    struct LoggedProcess {
        void read_output(bool running, TFunctionRef<void(FString const&)> on_line);

        FProcHandle process;
        void* output{};
        FString pending_line;
    };

    TSharedPtr<IInputProcessor> placement_focus_;
    TArray<LoggedProcess> players_;
    FTSTicker::FDelegateHandle player_ticker_;
    LoggedProcess refresh_;
    TOptional<FAsyncTaskNotification> refresh_notification_;
    FTSTicker::FDelegateHandle refresh_ticker_;
    FString refresh_level_;
};
