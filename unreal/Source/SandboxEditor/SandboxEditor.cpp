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
#include <ioj/paths.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCore/PathConversion.h>

#include "Containers/UnrealString.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Editor/UnrealEdEngine.h"
#include "EditorModeManager.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/Platform.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Internationalization.h"
#include "LevelEditorViewport.h"
#include "Logging/LogMacros.h"
#include "Logging/LogVerbosity.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/MonitoredProcess.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "UnrealEdGlobals.h"
#include <Components/SceneComponent.h>
#include <Engine/Level.h>
#include <Engine/World.h>
#include <Misc/CoreDelegates.h>
#include <Misc/TransactionObjectEvent.h>
#include <UObject/ObjectSaveContext.h>
#define LOCTEXT_NAMESPACE "FSandboxEditorModule"

namespace ioj::editor {
static void refresh_current_world_scheme_previews() {
    auto* const world{GEditor ? GEditor->GetEditorWorldContext().World() : nullptr};
    if (IsValid(world)) {
        refresh_scheme_previews(*world);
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

    auto const document{find_level_authoring_document(*level)};
    return document && *document && !(*document)->source_path.IsEmpty() ? *document : nullptr;
}

auto prepare_staged_level(AS7LevelAuthoringDocument& document) -> S7AuthoringResult<FString> {
    if (document.source_path.IsEmpty()) {
        return std::unexpected{FString{TEXT("Link a level script before playing the mission.")}};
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
auto start_development_cook(CookAction action) -> TUniquePtr<FMonitoredProcess> {
    auto const* preset{action == CookAction::CookOnly ? TEXT("development-cook-only")
                                                      : TEXT("development-editor-cook-and-stage")};
    auto process{
        MakeUnique<FMonitoredProcess>(TEXT("cmake.exe"),
                                      FString::Printf(TEXT("--workflow --preset %s"), preset),
                                      repository_directory(),
                                      true)};
    process->OnOutput().BindLambda(
        [](FString const& line) { UE_LOG(LogSandboxEditor, Display, TEXT("%s"), *line); });
    process->OnCompleted().BindLambda([cook = process.Get(), preset](int32 code) {
        auto const& tail{cook->GetFullOutputWithoutDelegate()};
        if (!tail.IsEmpty()) {
            UE_LOG(LogSandboxEditor, Display, TEXT("%s"), *tail);
        }
        if (code == 0) {
            UE_LOG(LogSandboxEditor, Display, TEXT("%s completed."), preset);
        } else {
            UE_LOG(LogSandboxEditor, Error, TEXT("%s failed (exit %d)."), preset, code);
        }
    });
    UE_LOG(LogSandboxEditor, Display, TEXT("Starting %s."), preset);
    if (!process->Launch()) {
        UE_LOG(LogSandboxEditor, Error, TEXT("Could not start cmake.exe for %s."), preset);
        return {};
    }

    return process;
}
auto launch_staged_level(FString const& level,
                         bool exit_when_ready,
                         levels::ObserverCameraPose const* view,
                         FString const& user_directory) -> S7AuthoringResult<FProcHandle> {
    FString executable;
    auto const marker{to_unreal_path(paths::staged_player_marker(*FPaths::ProjectSavedDir()))};
    FFileHelper::LoadFileToString(executable, *marker);
    executable.TrimStartAndEndInline();
    if (!FPaths::FileExists(executable)) {
        return std::unexpected{
            FString::Printf(TEXT("Build the Development stage to launch ioj.exe (%s)."), *marker)};
    }

    auto const scripts{level_scripts_directory()};
    auto args{FString::Printf(TEXT("--display-mode windowed --editor-scripts \"%s\" %s \"%s\""),
                              *scripts,
                              view ? TEXT("observe") : TEXT("play"),
                              *level)};
    if (view) {
        args += FString::Printf(TEXT(" --position %.9g %.9g %.9g --orientation %.9g %.9g %.9g"),
                                view->position.x(),
                                view->position.y(),
                                view->position.z(),
                                view->orientation.pitch,
                                view->orientation.yaw,
                                view->orientation.roll);
    }

    if (exit_when_ready) {
        args += TEXT(" --exit-when-ready");
    }
    if (!user_directory.IsEmpty()) {
        args += FString::Printf(TEXT(" --user-dir \"%s\""), *user_directory);
    }

    auto const directory{FPaths::GetPath(executable)};

    auto process{FPlatformProcess::CreateProc(
        *executable, *args, true, false, false, nullptr, 0, *directory, nullptr)};
    if (!process.IsValid()) {
        return std::unexpected{FString::Printf(TEXT("Could not launch %s"), *executable)};
    }

    return process;
}

static void launch_level(FString const& level, levels::ObserverCameraPose const* view = nullptr) {
    auto process{launch_staged_level(level, false, view)};
    if (!process) {
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(process.error()));
        return;
    }

    FPlatformProcess::CloseProc(*process);
}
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
    refresh_process_.Reset();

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
        if (property != GET_MEMBER_NAME_CHECKED(AS7LevelAuthoringDocument, default_team)) {
            document->set_needs_export(true);
        }
        return;
    }

    auto document{ioj::editor::find_level_authoring_document(*actor->GetLevel())};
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
        for (auto const& group : editor_proxy_levels({actor})) {
            auto const document{ioj::editor::find_level_authoring_document(*group.Key)};
            if (document && *document) {
                ioj::editor::apply_s7_proxy_settings(*actor, **document);
            }
            ioj::editor::name_placed_s7_proxies(*group.Key, group.Value);
        }
    }

    on_actor_changed(actor);
}
void FSandboxEditorModule::on_actors_placed(UObject*, TArray<AActor*> const& actors) {
    for (auto const& group : editor_proxy_levels(actors)) {
        auto const document{ioj::editor::find_level_authoring_document(*group.Key)};
        if (document && *document) {
            for (auto* actor : group.Value) {
                ioj::editor::set_s7_proxy_team(*actor, (*document)->default_team);
            }
        }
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
            auto const document{ioj::editor::find_level_authoring_document(*level)};
            if (document && *document) {
                ioj::editor::refresh_s7_proxy_settings(*level, **document);
            }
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
            document && (change.HasPendingKillChange() ||
                         properties.Contains(
                             GET_MEMBER_NAME_CHECKED(AS7LevelAuthoringDocument, source_path)))) {
            auto* const level{document->GetLevel()};
            auto* const world{level ? level->GetWorld() : nullptr};
            if (world && world->WorldType == EWorldType::Editor && !world->bIsTearingDown) {
                if (IsValid(document)) {
                    ioj::editor::refresh_s7_proxy_settings(*level, *document);
                } else {
                    ioj::editor::set_s7_proxy_settings(*level, *document, {});
                }
            }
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
    auto document{ioj::editor::find_level_authoring_document(level)};
    if (!document) {
        UE_LOG(LogS7LevelAuthoring, Warning, TEXT("%s"), *document.error());
        return;
    }

    if (!*document) {
        return;
    }

    auto stale{ioj::editor::s7_scene_needs_export(**document)};
    if (!stale) {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("Exporting %s: %s"),
               *ioj::editor::s7_editor_config_path(**document),
               *stale.error());
    } else if (*stale) {
        auto exported{ioj::editor::export_s7_editor_config(level, **document)};
        if (!exported) {
            UE_LOG(LogS7LevelAuthoring,
                   Warning,
                   TEXT("Exporting %s: %s"),
                   *ioj::editor::s7_editor_config_path(**document),
                   *exported.error());
        }
    } else if ((*document)->needs_export) {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("Scene edits were not exported. %s does not import %s."),
               *(*document)->source_path,
               *ioj::editor::s7_editor_config_path(**document));
    }
}
bool FSandboxEditorModule::can_play_level() const {
    return !refresh_process_ && ioj::editor::current_level_document();
}

bool FSandboxEditorModule::can_view_level() const {
    return can_play_level() && GCurrentLevelEditingViewportClient &&
           GCurrentLevelEditingViewportClient->IsPerspective();
}

void FSandboxEditorModule::play_level(LevelAction action) {
    auto* document{ioj::editor::current_level_document()};
    if (!document || refresh_process_) {
        return;
    }

    TOptional<ioj::levels::ObserverCameraPose> view;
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
        view = ioj::levels::ObserverCameraPose{ioj::Vector3f{position}, ioj::Rotator3f{rotation}};
    }

    auto level{ioj::editor::prepare_staged_level(*document)};
    if (!level) {
        UE_LOG(LogS7LevelAuthoring,
               Error,
               TEXT("Preparing %s for Play: %s"),
               *document->source_path,
               *level.error());
        FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(level.error()));
        return;
    }

    if (action != LevelAction::RefreshAndPlay) {
        ioj::editor::launch_level(*level, view.GetPtrOrNull());
        return;
    }

    start_cook(MoveTemp(*level));
}

void FSandboxEditorModule::start_cook(FString level_to_play) {
    if (refresh_process_) {
        return;
    }

    refresh_process_ = ioj::editor::start_development_cook(
        level_to_play.IsEmpty() ? ioj::editor::CookAction::CookOnly
                                : ioj::editor::CookAction::CookAndStage);
    if (!refresh_process_) {
        return;
    }

    refresh_level_ = MoveTemp(level_to_play);
    refresh_ticker_ = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateRaw(this, &FSandboxEditorModule::poll_refresh), 0.5f);
}

bool FSandboxEditorModule::poll_refresh(float) {
    if (refresh_process_->Update()) {
        return true;
    }

    auto const code{refresh_process_->GetReturnCode()};
    refresh_process_.Reset();
    if (code == 0 && !refresh_level_.IsEmpty()) {
        ioj::editor::launch_level(refresh_level_);
    }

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
        "SandboxCookContent",
        FUIAction{FExecuteAction::CreateLambda([this] { start_cook({}); }),
                  FCanExecuteAction::CreateLambda([this] { return !refresh_process_; })},
        LOCTEXT("CookContent", "Cook Content"),
        LOCTEXT("CookContentTip",
                "Incrementally cook saved game assets. See the Output Log for progress."),
        FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Refresh")));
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
            if (!result) {
                UE_LOG(LogS7LevelAuthoring,
                       Error,
                       TEXT("Exporting %s: %s"),
                       *ioj::editor::entity_geometry_path(),
                       *result.error());
            }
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
