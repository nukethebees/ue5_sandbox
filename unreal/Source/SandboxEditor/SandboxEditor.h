#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "Misc/MonitoredProcess.h"
#include "Modules/ModuleManager.h"

class AActor;
class IInputProcessor;
class FObjectPreSaveContext;
struct FPropertyChangedEvent;
class UWorld;
class FTransactionObjectEvent;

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
    void start_cook(FString level_to_play);
    bool can_play_level() const;
    bool can_view_level() const;
    bool poll_refresh(float delta_seconds);

    TSharedPtr<IInputProcessor> placement_focus_;
    TUniquePtr<FMonitoredProcess> refresh_process_;
    FTSTicker::FDelegateHandle refresh_ticker_;
    FString refresh_level_;
};
