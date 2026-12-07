#include "SandboxEditor/SandboxEditor.h"

#include "SandboxEditor/levels/S7EntityGeometryExport.h"
#include "SandboxEditor/levels/S7LevelAuthoringActors.h"
#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"
#include "SandboxEditor/levels/S7LevelAuthoringMode.h"
#include "SandboxEditor/levels/S7LevelAuthoringSession.h"
#include "SandboxEditor/levels/S7LevelPlayableSetup.h"
#include "SandboxEditor/levels/S7SchemePreviews.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include "SandboxGameShared/utilities/macros/null_checks.hpp"
#include <ioj/levels/launch_options.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <SandboxCore/editor_paths.h>

#include "Containers/UnrealString.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Editor/UnrealEdEngine.h"
#include "EditorModeManager.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/IConsoleManager.h"
#include "HAL/Platform.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Internationalization.h"
#include "LevelEditorViewport.h"
#include "Logging/LogMacros.h"
#include "Logging/LogVerbosity.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "UnrealEdGlobals.h"
#include <Components/SceneComponent.h>
#include <Engine/Level.h>
#include <Engine/World.h>
#include <Framework/Docking/TabManager.h>
#include <Misc/CoreDelegates.h>
#include <Misc/TransactionObjectEvent.h>
#include <UObject/ObjectSaveContext.h>
#define LOCTEXT_NAMESPACE "FSandboxEditorModule"

DEFINE_LOG_CATEGORY_STATIC(LogMissionPlayer, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogMissionCook, Log, All);

namespace ioj::editor {
static void refresh_current_world_scheme_previews() {
    auto* const world{GEditor ? GEditor->GetEditorWorldContext().World() : nullptr};
    if (!world) {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("Refresh Scheme Previews requires an editor world."));
        return;
    }

    if (refresh_scheme_previews(*world)) {
        UE_LOG(LogS7LevelAuthoring,
               Display,
               TEXT("Refreshed Scheme previews in %s."),
               *world->GetName());
    }
}

static FAutoConsoleCommand refresh_scheme_previews_command{
    TEXT("ioj.RefreshSchemePreviews"),
    TEXT("Reload Scheme settings and refresh previews in the current editor world."),
    FConsoleCommandDelegate::CreateStatic(&refresh_current_world_scheme_previews)};

static auto current_level_document() -> AS7LevelAuthoringDocument* {
    auto* const world{GEditor ? GEditor->GetEditorWorldContext().World() : nullptr};
    auto* const level{world ? world->GetCurrentLevel() : nullptr};
    if (!level) {
        return nullptr;
    }

    auto const document{find_linked_level_document(*level)};
    return document ? *document : nullptr;
}

auto prepare_staged_level(AS7LevelAuthoringDocument& document) -> S7AuthoringResult<FString> {
    if (document.source_path.IsEmpty()) {
        return std::unexpected{
            FString{TEXT("Create or link a level script before playing this map.")}};
    }

    auto stale{s7_scene_needs_export(document)};
    if (!stale) {
        return std::unexpected{stale.error()};
    }

    if (document.needs_export && !*stale) {
        return std::unexpected{FString{
            TEXT("The mission does not import the edited scene. Restore its editor-config.scm "
                 "import or rebuild the scene from the mission before playing.")}};
    }

    if (*stale) {
        auto result{export_s7_editor_config(*document.GetLevel(), document)};
        if (!result) {
            return std::unexpected{result.error()};
        }
    }

    return s7_level_path(document);
}
auto refresh_staged_player(void* output_pipe) -> FProcHandle {
    auto const repository{repository_directory()};
    return FPlatformProcess::CreateProc(
        TEXT("cmake.exe"),
        TEXT("--build --preset development --target refresh-game-assets"),
        false,
        true,
        true,
        nullptr,
        0,
        *repository,
        output_pipe,
        nullptr,
        output_pipe);
}
auto launch_staged_level(FString const& level,
                         bool exit_when_ready,
                         void* output_pipe,
                         levels::ObserverView const* view) -> S7AuthoringResult<FProcHandle> {
    FString executable;
    auto const marker{FPaths::ProjectSavedDir() / TEXT("IojPlayer.path")};
    FFileHelper::LoadFileToString(executable, *marker);
    executable.TrimStartAndEndInline();
    if (!FPaths::FileExists(executable)) {
        return std::unexpected{
            FString::Printf(TEXT("Build the Development stage to launch ioj.exe (%s)."), *marker)};
    }

    auto const scripts{level_scripts_directory()};
    auto args{FString::Printf(
        TEXT("--display-mode windowed --editor-scripts \"%s\" --level \"%s\""), *scripts, *level)};
    if (view) {
        args += FString::Printf(TEXT(" --view-from %.17g %.17g %.17g %.17g %.17g %.17g"),
                                view->position.x(),
                                view->position.y(),
                                view->position.z(),
                                view->rotation.pitch,
                                view->rotation.yaw,
                                view->rotation.roll);
    }

    if (exit_when_ready) {
        args += TEXT(" --exit-when-ready");
    }

    auto const directory{FPaths::GetPath(executable)};

    auto process{FPlatformProcess::CreateProc(*executable,
                                              *args,
                                              true,
                                              false,
                                              false,
                                              nullptr,
                                              0,
                                              *directory,
                                              output_pipe,
                                              nullptr,
                                              output_pipe)};
    if (!process.IsValid()) {
        return std::unexpected{FString::Printf(TEXT("Could not launch %s"), *executable)};
    }

    return process;
}

}

void FSandboxEditorModule::launch_level(FString const& level,
                                        ioj::levels::ObserverView const* view) {
    void* reader{};
    void* writer{};
    if (!FPlatformProcess::CreatePipe(reader, writer)) {
        FMessageDialog::Open(
            EAppMsgType::Ok,
            LOCTEXT("PlayerPipeFailed", "Could not open the mission player's output pipe."));
        return;
    }

    auto process{ioj::editor::launch_staged_level(level, false, writer, view)};
    FPlatformProcess::ClosePipe(nullptr, writer);
    if (!process) {
        FPlatformProcess::ClosePipe(reader, nullptr);
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(process.error()));
        return;
    }

    UE_LOG(LogMissionPlayer, Display, TEXT("Launched %s"), *level);
    players_.Add(LoggedProcess{*process, reader, {}});
    if (players_.Num() == 1) {
        player_ticker_ = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateRaw(this, &FSandboxEditorModule::poll_players), 0.05f);
    }
}

void FSandboxEditorModule::LoggedProcess::read_output(bool running,
                                                      TFunctionRef<void(FString const&)> on_line) {
    auto chunk{FPlatformProcess::ReadPipe(output)};
    if (chunk.IsEmpty() && running) {
        return;
    }
    for (int32 bytes{}; !chunk.IsEmpty(); chunk = FPlatformProcess::ReadPipe(output)) {
        pending_line += chunk;
        bytes += chunk.Len() * sizeof(TCHAR);
        if (running && bytes >= 128 * 1024) {
            break;
        }
    }
    int32 start{};
    for (int32 i{}; i < pending_line.Len(); ++i) {
        if (pending_line[i] == TEXT('\n')) {
            auto line{pending_line.Mid(start, i - start)};
            line.RemoveFromEnd(TEXT("\r"));
            on_line(line);
            start = i + 1;
        }
    }
    pending_line.RightChopInline(start, EAllowShrinking::No);
    if (!running && !pending_line.IsEmpty()) {
        on_line(pending_line);
        pending_line.Reset();
    }
}

bool FSandboxEditorModule::poll_players(float) {
    for (int32 index{players_.Num() - 1}; index >= 0; --index) {
        auto& player{players_[index]};
        auto const running{FPlatformProcess::IsProcRunning(player.process)};
        player.read_output(running, [](FString const& line) {
            UE_LOG(LogMissionPlayer, Display, TEXT("%s"), *line);
        });
        if (running) {
            continue;
        }

        int32 code{};
        if (!FPlatformProcess::GetProcReturnCode(player.process, &code)) {
            UE_LOG(LogMissionPlayer, Warning, TEXT("Could not read mission player exit code"));
        } else if (code != 0) {
            UE_LOG(LogMissionPlayer,
                   Error,
                   TEXT("Mission player exited with code %d (0x%08X)"),
                   code,
                   static_cast<uint32>(code));
        } else {
            UE_LOG(LogMissionPlayer, Display, TEXT("Mission player exited normally"));
        }

        FPlatformProcess::ClosePipe(player.output, nullptr);
        FPlatformProcess::CloseProc(player.process);
        players_.RemoveAtSwap(index);
    }
    return !players_.IsEmpty();
}

void FSandboxEditorModule::StartupModule() {
    ioj::editor::register_scheme_previews();
    if (GEditor) {
        register_actor_events();
    } else {
        FCoreDelegates::GetOnPostEngineInit().AddRaw(this,
                                                     &FSandboxEditorModule::register_actor_events);
    }

    FCoreUObjectDelegates::OnObjectPropertyChanged.AddRaw(
        this, &FSandboxEditorModule::on_property_changed);
    FCoreUObjectDelegates::OnObjectTransacted.AddRaw(this, &FSandboxEditorModule::on_transacted);
    FEditorDelegates::PreSaveWorldWithContext.AddRaw(this,
                                                     &FSandboxEditorModule::on_pre_save_world);
#if UE_BUILD_DEVELOPMENT
    UE_LOG(LogTemp, Verbose, TEXT("FSandboxEditorModule starting up"));
#endif
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
        this, &FSandboxEditorModule::register_menu_extensions));
}
void FSandboxEditorModule::ShutdownModule() {
    unregister_placement_focus();
    ioj::editor::unregister_scheme_previews();
    FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
    FEditorDelegates::OnNewActorsPlaced.RemoveAll(this);
    FEditorDelegates::OnMapOpened.RemoveAll(this);
    if (GUnrealEd) {
        GUnrealEd->OnPasteActorsEnd().RemoveAll(this);
    }

    if (GEditor) {
        GEditor->OnLevelActorAdded().RemoveAll(this);
        GEditor->OnLevelActorDeleted().RemoveAll(this);
        GEditor->OnEndObjectMovement().RemoveAll(this);
    }

    FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
    FCoreUObjectDelegates::OnObjectTransacted.RemoveAll(this);
    FEditorDelegates::PreSaveWorldWithContext.RemoveAll(this);
    FTSTicker::GetCoreTicker().RemoveTicker(refresh_ticker_);
    FTSTicker::GetCoreTicker().RemoveTicker(player_ticker_);
    for (auto& player : players_) {
        FPlatformProcess::ClosePipe(player.output, nullptr);
        FPlatformProcess::CloseProc(player.process);
    }
    players_.Reset();
    if (refresh_.process.IsValid()) {
        FPlatformProcess::ClosePipe(refresh_.output, nullptr);
        FPlatformProcess::CloseProc(refresh_.process);
        refresh_notification_->SetComplete(
            LOCTEXT("StoppedWatchingCook", "Editor closed during cook and stage"), FText{}, false);
        refresh_notification_.Reset();
    }

    UToolMenus::UnRegisterStartupCallback(this);
    UToolMenus::UnregisterOwner(this);
}

namespace {
auto editor_proxy_levels(TArray<AActor*> const& actors) {
    TMap<ULevel*, TSet<AActor*>> levels;
    for (auto* actor : actors) {
        if (IsValid(actor) && !actor->IsTemplate() && actor->GetWorld() &&
            actor->GetWorld()->WorldType == EWorldType::Editor &&
            !ioj::editor::is_rebuilding_s7_level(*actor->GetLevel()) &&
            ioj::editor::resolve_s7_level_actor(*actor)) {
            levels.FindOrAdd(actor->GetLevel()).Add(actor);
        }
    }

    return levels;
}
void mark_s7_edit(UObject* object, FName property = NAME_None) {
    if (!object || object->IsTemplate() || object->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad)) {
        return;
    }

    if (property == TEXT("show_connection_range") || property == TEXT("show_detection_range") ||
        property == TEXT("show_weapon_reach")) {
        return;
    }

    auto* actor{Cast<AActor>(object)};
    if (auto* component{Cast<USceneComponent>(object)}) {
        actor = component->GetOwner();
    }

    auto* world{actor ? actor->GetWorld() : nullptr};
    if (!world || world->WorldType != EWorldType::Editor || world->bIsTearingDown) {
        return;
    }

    if ((property == TEXT("team") || property == TEXT("custom_name") ||
         property == TEXT("weapon")) &&
        !ioj::editor::is_rebuilding_s7_level(*actor->GetLevel())) {
        ioj::editor::name_placed_s7_proxies(*actor->GetLevel(), {actor});
    }

    if (auto* document{Cast<AS7LevelAuthoringDocument>(actor)}) {
        document->set_needs_export(!document->source_path.IsEmpty());
        return;
    }

    auto document{ioj::editor::find_linked_level_document(*actor->GetLevel())};
    if (!document || !*document) {
        return;
    }

    auto const* config{(*document)->level_config.Get()};
    if (config && ioj::FLevelCollisionHost::exports_actor(*actor, config->collision_grid)) {
        (*document)->set_needs_export(true);
        return;
    }

    if (object != actor && object != actor->GetRootComponent()) {
        return;
    }

    auto const resolved{ioj::editor::resolve_s7_level_actor(*actor)};
    if (!resolved || (!resolved->export_to_script && property != TEXT("export_to_script"))) {
        return;
    }

    if (property == TEXT("ActorLabel") &&
        (*document)->entities.ContainsByPredicate(
            [actor](auto const& binding) { return binding.actor == actor; })) {
        return;
    }
    (*document)->set_needs_export(true);
}
}
void FSandboxEditorModule::register_actor_events() {
    if (GEditor) {
        GEditor->OnLevelActorAdded().AddRaw(this, &FSandboxEditorModule::on_actor_added);
        FEditorDelegates::OnNewActorsPlaced.AddRaw(this, &FSandboxEditorModule::on_actors_placed);
        FEditorDelegates::OnMapOpened.AddRaw(this, &FSandboxEditorModule::on_map_opened);
        if (GUnrealEd) {
            GUnrealEd->OnPasteActorsEnd().AddRaw(this, &FSandboxEditorModule::on_actors_pasted);
        }
        GEditor->OnLevelActorDeleted().AddRaw(this, &FSandboxEditorModule::on_actor_changed);
        GEditor->OnEndObjectMovement().AddRaw(this, &FSandboxEditorModule::on_movement_finished);
    }
}
void FSandboxEditorModule::on_actor_added(AActor* actor) {
    if (IsValid(actor) && !actor->HasAnyFlags(RF_WasLoaded)) {
        on_actors_placed(nullptr, {actor});
    }

    on_actor_changed(actor);
}
void FSandboxEditorModule::on_actors_placed(UObject*, TArray<AActor*> const& actors) {
    for (auto const& group : editor_proxy_levels(actors)) {
        ioj::editor::name_placed_s7_proxies(*group.Key, group.Value);
    }
}
void FSandboxEditorModule::on_actors_pasted(TArray<AActor*> const& actors) {
    for (auto const& group : editor_proxy_levels(actors)) {
        ioj::editor::name_placed_s7_proxies(*group.Key, group.Value);
    }
}
void FSandboxEditorModule::on_map_opened(FString const&, bool) {
    auto* world{GEditor->GetEditorWorldContext().World()};
    if (IsValid(world)) {
        ioj::editor::on_scheme_preview_map_opened(*world);
        for (auto* level : world->GetLevels()) {
            ioj::editor::refresh_s7_proxy_labels(*level);
        }
    }
}
void FSandboxEditorModule::on_actor_changed(AActor* actor) {
    if (!Cast<AS7LevelAuthoringDocument>(actor)) {
        mark_s7_edit(actor);
    }
}
void FSandboxEditorModule::on_movement_finished(UObject& object) {
    mark_s7_edit(&object);
}
void FSandboxEditorModule::on_property_changed(UObject* object, FPropertyChangedEvent& change) {
    if (!(change.ChangeType & EPropertyChangeType::Interactive)) {
        mark_s7_edit(object, change.GetPropertyName());
    }
}
void FSandboxEditorModule::on_transacted(UObject* object, FTransactionObjectEvent const& change) {
    if (change.GetEventType() == ETransactionObjectEventType::UndoRedo) {
        auto const& properties{change.GetChangedProperties()};
        if (auto* document{Cast<AS7LevelAuthoringDocument>(object)};
            IsValid(document) &&
            properties.Contains(GET_MEMBER_NAME_CHECKED(AS7LevelAuthoringDocument, source_path))) {
            ioj::editor::refresh_scheme_previews(*document->GetWorld());
        }
        if (properties.IsEmpty()) {
            mark_s7_edit(object);
        } else {
            for (auto const property : properties) {
                mark_s7_edit(object, property);
            }
        }
    }
}
void FSandboxEditorModule::on_pre_save_world(UWorld* world, FObjectPreSaveContext context) {
    if (!world || world->WorldType != EWorldType::Editor || context.IsCooking() ||
        context.IsProceduralSave() || context.IsFromAutoSave()) {
        return;
    }

    auto& level{*world->PersistentLevel};
    auto document{ioj::editor::find_linked_level_document(level)};
    if (!document) {
        UE_LOG(LogS7LevelAuthoring, Warning, TEXT("%s"), *document.error());
        return;
    }

    if (!*document) {
        return;
    }

    auto stale{ioj::editor::s7_scene_needs_export(**document)};
    if (!stale) {
        UE_LOG(LogS7LevelAuthoring, Warning, TEXT("Scene export failed: %s"), *stale.error());
    } else if (*stale) {
        auto exported{ioj::editor::export_s7_editor_config(level, **document)};
        if (!exported) {
            UE_LOG(
                LogS7LevelAuthoring, Warning, TEXT("Scene export failed: %s"), *exported.error());
        }
    }
}
bool FSandboxEditorModule::can_play_level() const {
    return can_refresh_assets() && ioj::editor::current_level_document();
}

bool FSandboxEditorModule::can_refresh_assets() const {
    return !refresh_.process.IsValid();
}

bool FSandboxEditorModule::can_view_level() const {
    return can_play_level() && GCurrentLevelEditingViewportClient &&
           GCurrentLevelEditingViewportClient->IsPerspective();
}

void FSandboxEditorModule::play_level(LevelAction action) {
    auto* document{ioj::editor::current_level_document()};
    if (!document || refresh_.process.IsValid()) {
        return;
    }

    TOptional<ioj::levels::ObserverView> view;
    if (action == LevelAction::View) {
        auto const* viewport{GCurrentLevelEditingViewportClient};
        if (!viewport || !viewport->IsPerspective()) {
            UE_LOG(LogS7LevelAuthoring,
                   Warning,
                   TEXT("View Mission requires a perspective viewport."));
            return;
        }

        auto const position{viewport->GetViewLocation()};
        auto const rotation{viewport->GetViewRotation()};
        view = ioj::levels::ObserverView{{position.X, position.Y, position.Z},
                                         {rotation.Pitch, rotation.Yaw, rotation.Roll}};
    }

    if (action == LevelAction::RefreshAndPlay) {
        UE_LOG(LogMissionCook,
               Display,
               TEXT("Refresh & Play started for %s."),
               *document->source_path);
    }
    auto level{ioj::editor::prepare_staged_level(*document)};
    if (!level) {
        if (action == LevelAction::RefreshAndPlay) {
            UE_LOG(LogMissionCook, Error, TEXT("Could not prepare mission: %s"), *level.error());
        }
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(level.error()));
        return;
    }

    if (action != LevelAction::RefreshAndPlay) {
        launch_level(*level, view.GetPtrOrNull());
        return;
    }

    refresh_game_assets(MoveTemp(*level));
}

void FSandboxEditorModule::refresh_game_assets(FString launch_after_refresh) {
    UE_LOG(LogMissionCook, Display, TEXT("Cooking saved assets for Play Mission."));
    FAsyncTaskNotificationConfig config;
    config.TitleText = launch_after_refresh.IsEmpty()
                         ? LOCTEXT("AssetsTitle", "Refresh Game Assets")
                         : LOCTEXT("RefreshTitle", "Refresh & Play");
    config.ProgressText = LOCTEXT("RefreshStarting", "Cooking saved assets…");
    config.bKeepOpenOnFailure = true;
    refresh_notification_.Emplace(config);
    refresh_notification_->SetHyperlink(
        FSimpleDelegate::CreateLambda(
            [] { FGlobalTabmanager::Get()->TryInvokeTab(FName{TEXT("OutputLog")}); }),
        LOCTEXT("RefreshOutputLog", "Open Output Log"));

    void* writer{};
    auto const has_pipe{FPlatformProcess::CreatePipe(refresh_.output, writer)};
    if (has_pipe) {
        refresh_.process = ioj::editor::refresh_staged_player(writer);
        FPlatformProcess::ClosePipe(nullptr, writer);
    }
    if (!refresh_.process.IsValid()) {
        auto const reason{
            has_pipe ? LOCTEXT("RefreshStartFailed", "Could not start the CMake workflow.")
                     : LOCTEXT("RefreshPipeFailed", "Could not open the cook output pipe.")};
        UE_LOG(LogMissionCook, Error, TEXT("%s"), *reason.ToString());
        refresh_notification_->SetComplete(config.TitleText, reason, false);
        refresh_notification_.Reset();
        FPlatformProcess::ClosePipe(refresh_.output, nullptr);
        refresh_ = {};
        return;
    }

    refresh_level_ = MoveTemp(launch_after_refresh);
    refresh_ticker_ = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateRaw(this, &FSandboxEditorModule::poll_refresh), 0.05f);
}

bool FSandboxEditorModule::poll_refresh(float) {
    auto const running{FPlatformProcess::IsProcRunning(refresh_.process)};
    refresh_.read_output(running, [this](FString const& line) {
        if (line.IsEmpty()) {
            return;
        }
        UE_LOG(LogMissionCook, Display, TEXT("%s"), *line);
        if (line.Contains(TEXT("Staging for Play Mission"))) {
            refresh_notification_->SetProgressText(
                LOCTEXT("RefreshStaging", "Staging for Play Mission…"));
        } else if (auto const index{line.Find(TEXT("Cooked packages "))}; index != INDEX_NONE) {
            refresh_notification_->SetProgressText(FText::FromString(line.Mid(index)));
        }
    });
    if (running) {
        return true;
    }

    int32 code{INDEX_NONE};
    auto const success{FPlatformProcess::GetProcReturnCode(refresh_.process, &code) && code == 0};
    FPlatformProcess::ClosePipe(refresh_.output, nullptr);
    FPlatformProcess::CloseProc(refresh_.process);
    refresh_ = {};
    if (success) {
        UE_LOG(LogMissionCook, Display, TEXT("Game assets ready."));
        refresh_notification_->SetComplete(
            LOCTEXT("RefreshDone", "Game assets ready"),
            refresh_level_.IsEmpty() ? FText{} : LOCTEXT("RefreshLaunching", "Launching mission…"),
            true);
        if (!refresh_level_.IsEmpty()) {
            launch_level(refresh_level_);
        }
    } else {
        auto const reason{FText::Format(
            LOCTEXT("RefreshFailed", "Development cook and stage failed (exit {0})."), code)};
        UE_LOG(LogMissionCook, Error, TEXT("%s"), *reason.ToString());
        refresh_notification_->SetComplete(
            reason, LOCTEXT("RefreshSeeLog", "See the Output Log for details."), false);
    }

    refresh_notification_.Reset();
    refresh_level_.Reset();
    return false;
}

// Menu Extensions
void FSandboxEditorModule::register_menu_extensions() {
    register_placement_focus();

    FToolMenuOwnerScoped owner{this};
    TRY_INIT_PTR(tool_menus, UToolMenus::Get());

    auto* const play_menu{tool_menus->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar")};
    play_menu->FindOrAddSection("Play").AddEntry(FToolMenuEntry::InitToolBarButton(
        "SandboxPlayExternalLevel",
        FUIAction{
            FExecuteAction::CreateRaw(this, &FSandboxEditorModule::play_level, LevelAction::Play),
            FCanExecuteAction::CreateRaw(this, &FSandboxEditorModule::can_play_level)},
        LOCTEXT("PlayMission", "Play Mission"),
        LOCTEXT("PlayMissionTip",
                "Export scene changes and run this mission with the staged Development player"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "PlayWorld.PlayInViewport")));

    play_menu->FindOrAddSection("Play").AddEntry(FToolMenuEntry::InitToolBarButton(
        "SandboxViewExternalLevel",
        FUIAction{
            FExecuteAction::CreateRaw(this, &FSandboxEditorModule::play_level, LevelAction::View),
            FCanExecuteAction::CreateRaw(this, &FSandboxEditorModule::can_view_level)},
        LOCTEXT("ViewMission", "View Mission"),
        LOCTEXT(
            "ViewMissionTip",
            "Export scene changes and watch this mission from the current perspective viewport"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Viewports")));

    play_menu->FindOrAddSection("Play").AddEntry(FToolMenuEntry::InitToolBarButton(
        "SandboxRefreshPlayLevel",
        FUIAction{FExecuteAction::CreateRaw(
                      this, &FSandboxEditorModule::play_level, LevelAction::RefreshAndPlay),
                  FCanExecuteAction::CreateRaw(this, &FSandboxEditorModule::can_play_level)},
        LOCTEXT("RefreshPlay", "Refresh & Play"),
        LOCTEXT("RefreshPlayTip",
                "Cook saved asset changes, stage the Development player, and run this mission"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Refresh")));

    play_menu->FindOrAddSection("Play").AddEntry(FToolMenuEntry::InitToolBarButton(
        "SandboxRefreshGameAssets",
        FUIAction{
            FExecuteAction::CreateRaw(this, &FSandboxEditorModule::refresh_game_assets, FString{}),
            FCanExecuteAction::CreateRaw(this, &FSandboxEditorModule::can_refresh_assets)},
        LOCTEXT("AssetsTitle", "Refresh Game Assets"),
        LOCTEXT("RefreshAssetsTip",
                "Incrementally cook saved assets and stage them for the next Play or View Mission"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Refresh")));

    TRY_INIT_PTR(menu, tool_menus->ExtendMenu("LevelEditor.LevelEditorToolBar.User"));
    FToolMenuSection& section{menu->AddSection("SandboxTools", FText::FromString("Sandbox Tools"))};

    section.AddEntry(FToolMenuEntry::InitToolBarButton(
        "SpaceGameLevelAuthoring",
        FUIAction(FExecuteAction::CreateLambda(
            []() { GLevelEditorModeTools().ActivateMode(US7LevelAuthoringMode::mode_id); })),
        FText::FromString("Space Game Level"),
        FText::FromString("Open the S7 level-authoring mode"),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Edit")));

    auto& resource_tools{tool_menus->ExtendMenu("LevelEditor.MainMenu.Tools")
                             ->FindOrAddSection("SandboxTools", LOCTEXT("Tools", "Space Game"))};
    resource_tools.AddMenuEntry(
        "RefreshSchemePreviews",
        LOCTEXT("RefreshSchemePreviews", "Refresh Scheme Previews"),
        LOCTEXT("RefreshSchemePreviewsTip", "Reload Scheme settings for previews in this world."),
        FSlateIcon{},
        FUIAction{
            FExecuteAction::CreateStatic(&ioj::editor::refresh_current_world_scheme_previews)});
    resource_tools.AddMenuEntry(
        "ExportEntityGeometry",
        LOCTEXT("Geometry", "Export Entity Geometry"),
        LOCTEXT("GeometryTip", "Export shared mesh bounds and attachment points."),
        FSlateIcon{},
        FUIAction{FExecuteAction::CreateLambda([] {
            auto const result{
                ioj::editor::export_entity_geometry(ioj::editor::entity_geometry_path())};
            FMessageDialog::Open(EAppMsgType::Ok,
                                 result ? LOCTEXT("SavedGeometry", "Saved shared entity geometry.")
                                        : FText::FromString(result.error()));
        })});
#if UE_BUILD_DEVELOPMENT
    UE_LOG(LogTemp, Log, TEXT("FSandboxEditorModule registered menu extensions"));
#endif
}
#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FSandboxEditorModule, SandboxEditor)
