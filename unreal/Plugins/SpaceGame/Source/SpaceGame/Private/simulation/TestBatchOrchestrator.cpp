#include "SpaceGame/simulation/TestBatchOrchestrator.h"

#include "SpaceGame/UnrealEndpoint.h"
#include <ioj/expected.h>
#include <ioj/host/messages.h>
#include <ioj/levels/launch_options.h>
#include <SandboxGameShared/utilities/actor_utils.h>
#include <SpaceGame/levels/LevelCompletion.h>
#include <SpaceGame/ships/player/SpaceGamePlayerController.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGamePresentation/audio/GameAudio.h>
#include <SpaceGamePresentation/entities/TestBatchActorCore.h>
#include <SpaceGameRendering/SparkRendererComponent.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCoreEngine/ColourConversion.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>
#include <SandboxShaders/GpuStarfield/GpuStarfieldActor.h>

#include "Logging/LogVerbosity.h"
#include <Components/InstancedStaticMeshComponent.h>
#include <CoreGlobals.h>
#include <Engine/GameInstance.h>
#include <Engine/StaticMesh.h>
#include <Engine/World.h>
#include <EngineUtils.h>
#include <Kismet/GameplayStatics.h>
#include <Materials/MaterialInterface.h>
#include <Misc/Paths.h>
#include <SandboxISMCComponent.h>
#include <UObject/ConstructorHelpers.h>

#include <expected>
#include <optional>

namespace ioj {
/* **************************************** */
// Lifecycle and simulation control
/* **************************************** */
ATestBatchOrchestrator::ATestBatchOrchestrator() {
    PrimaryActorTick.bCanEverTick = false;

    collision_grid_visualization = CreateDefaultSubobject<UCollisionGridVisualizationComponent>(
        TEXT("CollisionGridVisualization"));
    RootComponent = collision_grid_visualization;
    laser_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Lasers"));
    laser_instances_->SetupAttachment(RootComponent);
    beam_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Beams"));
    beam_instances_->SetupAttachment(RootComponent);
    bomb_renderer_ = CreateDefaultSubobject<UEnergyBombRendererComponent>(TEXT("Bombs"));
    bomb_renderer_->SetupAttachment(RootComponent);
    spark_renderer_ = CreateDefaultSubobject<USparkRendererComponent>(TEXT("Sparks"));
    spark_renderer_->SetupAttachment(RootComponent);
    capital_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CapitalShips"));
    capital_instances_->SetupAttachment(RootComponent);
    dying_capital_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DyingCapitalShips"));
    dying_capital_instances_->SetupAttachment(RootComponent);
    fighter_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Fighters"));
    fighter_instances_->SetupAttachment(RootComponent);
    repair_craft_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RepairCraft"));
    repair_craft_instances_->SetupAttachment(RootComponent);
    for (auto const* name : {TEXT("Mines"),
                             TEXT("Asteroids"),
                             TEXT("Generators"),
                             TEXT("Relays"),
                             TEXT("PointsFactories"),
                             TEXT("Consumers"),
                             TEXT("Producers"),
                             TEXT("Transports"),
                             TEXT("MissilePlatforms"),
                             TEXT("Missiles"),
                             TEXT("ResourceDeposits")}) {
        auto* instances{CreateDefaultSubobject<UInstancedStaticMeshComponent>(name)};
        instances->SetupAttachment(RootComponent);
        instances->SetMobility(EComponentMobility::Movable);
        world_mesh_instances_.Add(instances);
    }
    turret_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Turrets"));
    turret_instances_->SetupAttachment(RootComponent);
    spinner_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Spinners"));
    spinner_instances_->SetupAttachment(RootComponent);
    soft_target_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SoftTargets"));
    soft_target_instances_->SetupAttachment(RootComponent);

    set_actor_component_mobility(*this, EComponentMobility::Static);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> const cylinder{
        TEXT("/Engine/BasicShapes/Cylinder.Cylinder")};
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> const beam_material{
        TEXT("/SpaceGame/Generated/Materials/M_TurretBeam.M_TurretBeam")};
    batch::configure_ismc(*beam_instances_,
                          {.mobility = EComponentMobility::Movable,
                           .mesh = cylinder.Object.Get(),
                           .material = beam_material.Object.Get(),
                           .num_custom_data_floats = 3});
    laser_instances_->SetMobility(EComponentMobility::Movable);
    bomb_renderer_->SetMobility(EComponentMobility::Movable);
    dying_capital_instances_->SetMobility(EComponentMobility::Movable);
    fighter_instances_->SetMobility(EComponentMobility::Movable);
    repair_craft_instances_->SetMobility(EComponentMobility::Movable);
    soft_target_instances_->SetMobility(EComponentMobility::Movable);
    bind_presentation_components();
}
void ATestBatchOrchestrator::PostLoad() {
    Super::PostLoad();
    bind_presentation_components();
    refresh_collision_grid_visualization();
}
void ATestBatchOrchestrator::report_world_ready() {
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    if (!HasActorBegunPlay() || !IsValid(level_config) ||
        !IsValid(Cast<ASpaceGamePlayerController>(GetWorld()->GetFirstPlayerController()))) {
        unreal_endpoint().level_initialized(
            "Level world is missing its configuration or player controller");
        return;
    }
    unreal_endpoint().level_world_ready(*this);
#endif
}
void ATestBatchOrchestrator::EndPlay(EEndPlayReason::Type const end_play_reason) {
    release_level();
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    unreal_endpoint().release_world(*this);
#endif
    Super::EndPlay(end_play_reason);
}
void ATestBatchOrchestrator::release_level() {
    if (IsValid(player_ship)) {
        player_ship->clear_player_frame();
    }

    presentation_host_.reset();
    status_ = {};
}
/* **************************************** */
// Level configuration
/* **************************************** */
auto ATestBatchOrchestrator::set_level_config(USpaceGameLevelConfig& config) -> bool {
    if (has_level()) {
        UE_LOG(LogSandbox,
               Error,
               TEXT("Reset the level simulation before replacing its configuration"));
        return false;
    }

    if (!ensureAlwaysMsgf(config.is_valid(is_presentation_enabled()),
                          TEXT("Level config is invalid"))) {
        return false;
    }

#if WITH_EDITOR
    if (auto const* const world{GetWorld()}; IsValid(world) && !world->IsGameWorld()) {
        Modify();
        if (IsValid(player_ship)) {
            player_ship->Modify();
        }
    }
#endif

    level_config = &config;
    refresh_collision_grid_visualization();
    return true;
}

/* **************************************** */
// Player actor
/* **************************************** */
void ATestBatchOrchestrator::clear_player_ship() {
    if (IsValid(player_ship)) {
        player_ship->clear_player_frame();
    }

    player_ship = nullptr;
}

/* **************************************** */
// Level preparation and startup
/* **************************************** */
auto ATestBatchOrchestrator::initialize_level(presentation::LevelInit const& level,
                                              presentation::LevelFrame const& frame)
    -> FLevelLoadResult {
    presentation_mode_ = level.setup.presentation_mode;
    auto const playerless_control_context{level.setup.control_context};
    auto const fail{[](ELevelLoadErrorCode const code, FString message) -> FLevelLoadResult {
        FLevelLoadErrors errors;
        errors.errors.Add({.code = code, .message = MoveTemp(message)});
        return ioj::err<FLevelLoadResult>(MoveTemp(errors));
    }};
    if (get_state() != sim::LevelState::Uninitialised) {
        return fail(ELevelLoadErrorCode::InvalidLevelState,
                    TEXT("Level loader requires an uninitialised orchestrator"));
    }

    auto* const world{GetWorld()};
    if (!IsValid(world)) {
        return fail(ELevelLoadErrorCode::InvalidWorld, TEXT("Orchestrator world is invalid"));
    }

    if (!IsValid(level_config)) {
        return fail(ELevelLoadErrorCode::InvalidLevelConfig,
                    TEXT("Level configuration is invalid"));
    }

    presentation_host_.get_hud_manager().configure(level.setup.hud);

    std::optional<FLevelVisualLoad> visual;
    if (is_presentation_enabled()) {
        auto* const controller{
            Cast<ASpaceGamePlayerController>(UGameplayStatics::GetPlayerController(world, 0))};
        if (!IsValid(controller)) {
            return fail(ELevelLoadErrorCode::MissingInfrastructure,
                        TEXT("Authored level requires a space-game player controller"));
        }

        if (!presentation_host_.components().is_valid()) {
            return fail(ELevelLoadErrorCode::MissingInfrastructure,
                        TEXT("Orchestrator simulation infrastructure is incomplete"));
        }

        visual.emplace(*controller, playerless_control_context);
    }

    auto loaded{FLevelLoader::load({.world = *world,
                                    .config = *level_config,
                                    .player_frame = frame.player,
                                    .camera = level.setup.camera,
                                    .player = player_ship,
                                    .visual = visual})};
    if (!loaded) {
        return loaded;
    }

    TArray<FString> messages;
    level_config->get_validation_errors(messages,
                                        is_presentation_enabled(),
                                        level.setup.presentation,
                                        level.setup.authored_repair_craft_count != 0);
    if (!messages.IsEmpty()) {
        return fail(ELevelLoadErrorCode::InvalidLevelConfig, FString::Join(messages, TEXT("\n")));
    }

    if (is_presentation_enabled()) {
        for (TActorIterator<AGpuStarfieldActor> actor{world}; actor; ++actor) {
            actor->set_starfield_settings(level.setup.starfield);
        }
    }

    auto* const audio{GetGameInstance()->GetSubsystem<UGameAudio>()};
    check(audio);
    status_ = frame.status;
    auto const& collision_grid{level.setup.presentation.collision_grid};
    collision_grid_settings_.grid = level.grid;
    collision_grid_settings_.line_colour = to_linear_colour(collision_grid.line_colour);
    collision_grid_settings_.line_thickness = collision_grid.line_thickness;
    collision_grid_settings_.max_divisions_per_axis = collision_grid.max_divisions_per_axis;
    if (GetWorld()->WorldType == EWorldType::Game) {
        collision_grid_settings_.visibility.bounds =
            level.setup.video_options.show_collision_bounds();
    }

    collision_grid_settings_.visibility.world_bounds =
        level.setup.video_options.show_world_bounds();
    refresh_collision_grid_visualization();
    if (is_presentation_enabled()) {
        presentation_host_.initialise(
            level_config->get_visual_config(level.setup),
            IsValid(player_ship)
                ? TOptional<FPlayerPresentationResources>{player_ship->get_presentation_resources()}
                : NullOpt,
            audio->facade(),
            level.static_bounds,
            level.radii,
            frame);
        auto* controller{
            CastChecked<ASpaceGamePlayerController>(GetWorld()->GetFirstPlayerController())};
        if (IsValid(player_ship)) {
            controller->Possess(player_ship);
        }
    }

    if (!is_presentation_enabled()) {
        auto* controller{Cast<ASpaceGamePlayerController>(GetWorld()->GetFirstPlayerController())};
        if (!IsValid(controller) || !controller->activate_run_controls()) {
            return fail(ELevelLoadErrorCode::MissingInfrastructure,
                        TEXT("Failed to activate simulation-only run controls"));
        }
    }

    UE_LOG(LogSandbox, Display, TEXT("Level ready: %s"), *to_fstring(level.setup.source_path));
    return {};
}
/* **************************************** */
// Presentation integration
/* **************************************** */
void ATestBatchOrchestrator::bind_presentation_components() {
    presentation_host_.bind_components({.lasers = laser_instances_,
                                        .beams = beam_instances_,
                                        .bombs = bomb_renderer_,
                                        .capital_ships = capital_instances_,
                                        .dying_capital_ships = dying_capital_instances_,
                                        .fighters = fighter_instances_,
                                        .repair_craft = repair_craft_instances_,
                                        .world_meshes = world_mesh_instances_,
                                        .turrets = turret_instances_,
                                        .spinners = spinner_instances_,
                                        .sparks = spark_renderer_,
                                        .soft_targets = soft_target_instances_,
                                        .collision_grid = collision_grid_visualization});
}
void ATestBatchOrchestrator::set_collision_overlays(FCollisionOverlayVisibility const visibility) {
    collision_grid_settings_.visibility = visibility;
    refresh_collision_grid_visualization();
}
void ATestBatchOrchestrator::refresh_collision_grid_visualization() {
    TOptional<FCollisionGridVisualizationSettings> settings;
    auto const visibility{collision_grid_settings_.visibility};
    if (visibility.any() && is_presentation_enabled() && has_level()) {
        settings.Emplace(collision_grid_settings_);
    }

    presentation_host_.configure_collision_grid(MoveTemp(settings));
}

/* **************************************** */
// Simulation state
/* **************************************** */
void ATestBatchOrchestrator::present_level(time_type const delta_seconds,
                                           presentation::LevelFrame const& frame) {
    check(has_level());
    status_ = frame.status;
    if (IsValid(player_ship) && frame.player) {
        auto const& player{*frame.player};
        player_ship->present_player(player.team, player.status.health, player.flight.ship_velocity);
    }
    presentation_host_.tick(delta_seconds, frame);

    for (auto const victim : frame.events.victims) {
        if (victim.entity_type() == sim::EntityType::PlayerShip && IsValid(player_ship)) {
            player_ship->handle_simulation_death();
            break;
        }
    }
}

void ATestBatchOrchestrator::finish_level(host::LevelCompletionView const& result) {
    auto completion{make_level_completion(result.level)};
    if (result.score_status != host::ScoreStatus::Unscored) {
        completion.team_kills = result.level.player_team_kills;
        completion.new_best_time = result.score_status == host::ScoreStatus::NewBest;
    }

    auto* const controller{
        Cast<ASpaceGamePlayerController>(UGameplayStatics::GetPlayerController(GetWorld(), 0))};
    if (IsValid(controller)) {
        controller->finish_level();
    }

    release_level();

    if (result.show_results && IsValid(controller)) {
        controller->show_level_completion(completion);
    }
}
/* **************************************** */
// Editor commands
/* **************************************** */
#if WITH_EDITOR
void ATestBatchOrchestrator::apply_level_config() {
    if (!IsValid(level_config)) {
        UE_LOG(LogSandbox, Error, TEXT("Cannot apply a null level config."));
        return;
    }

    set_level_config(*level_config);
}
#endif

} // namespace ioj
