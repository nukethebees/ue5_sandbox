#include "SpaceGame/presentation/LevelPresentationActor.h"

#include <ioj/expected.h>
#include <ioj/host/messages.h>
#include <ioj/levels/launch_options.h>
#include <SandboxGameShared/utilities/actor_utils.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGame/UnrealEndpoint.h>
#include <SpaceGameRendering/SparkRendererComponent.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCore/SrgbColourConversion.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>
#include <SandboxShaders/GpuStarfield/GpuStarfieldActor.h>

#include "Logging/LogVerbosity.h"
#include <Components/InstancedStaticMeshComponent.h>
#include <CoreGlobals.h>
#include <Engine/World.h>
#include <EngineUtils.h>
#include <GameFramework/PlayerController.h>
#include <Misc/Paths.h>
#include <SandboxISMCComponent.h>

#include <expected>
#include <optional>

namespace ioj {
/* **************************************** */
// World and level lifecycle
/* **************************************** */
ALevelPresentationActor::ALevelPresentationActor() {
    PrimaryActorTick.bCanEverTick = false;

    collision_grid_visualization = CreateDefaultSubobject<UCollisionGridVisualizationComponent>(
        TEXT("CollisionGridVisualization"));
    RootComponent = collision_grid_visualization;
    laser_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Lasers"));
    laser_instances_->SetupAttachment(RootComponent);
    spark_renderer_ = CreateDefaultSubobject<USparkRendererComponent>(TEXT("Sparks"));
    spark_renderer_->SetupAttachment(RootComponent);
    explosion_renderer_ =
        CreateDefaultSubobject<UExplosionEffectRendererComponent>(TEXT("Explosions"));
    explosion_renderer_->SetupAttachment(RootComponent);
    capital_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CapitalShips"));
    capital_instances_->SetupAttachment(RootComponent);
    fighter_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Fighters"));
    fighter_instances_->SetupAttachment(RootComponent);
    turret_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Turrets"));
    turret_instances_->SetupAttachment(RootComponent);
    mine_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Mines"));
    missile_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Missiles"));
    for (auto* component : {mine_instances_.Get(), missile_instances_.Get()}) {
        component->SetupAttachment(RootComponent);
        component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        component->SetGenerateOverlapEvents(false);
        component->SetCanEverAffectNavigation(false);
    }
    soft_target_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SoftTargets"));
    soft_target_instances_->SetupAttachment(RootComponent);

    set_actor_component_mobility(*this, EComponentMobility::Static);
    laser_instances_->SetMobility(EComponentMobility::Movable);
    fighter_instances_->SetMobility(EComponentMobility::Movable);
    explosion_renderer_->SetMobility(EComponentMobility::Movable);
    soft_target_instances_->SetMobility(EComponentMobility::Movable);
    bind_presentation_components();
}

void ALevelPresentationActor::report_world_ready() {
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    level_config_ = s7_level_config::load_canonical();
    if (!HasActorBegunPlay() || !IsValid(level_config_) ||
        !IsValid(GetWorld()->GetFirstPlayerController())) {
        unreal_endpoint().level_initialized("Level world requires a started presentation actor, "
                                            "runtime config and player controller");
        return;
    }

    unreal_endpoint().level_world_ready(*this);
#endif
}

void ALevelPresentationActor::EndPlay(EEndPlayReason::Type const end_play_reason) {
    release_level();
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    unreal_endpoint().release_world(*this);
#endif
    Super::EndPlay(end_play_reason);
}
void ALevelPresentationActor::release_level() {
    if (IsValid(player_ship_)) {
        player_ship_->clear_player_frame();
    }

    presentation_host_.reset();
    status_ = {};
}

/* **************************************** */
// Level preparation and startup
/* **************************************** */
auto ALevelPresentationActor::initialize_level(presentation::LevelInit const& level,
                                               presentation::LevelFrame const& frame)
    -> FLevelLoadResult {
    presentation_mode_ = level.setup.presentation_mode;
    auto const fail{[](ELevelLoadErrorCode const code, FString message) -> FLevelLoadResult {
        FLevelLoadErrors errors;
        errors.errors.Add({.code = code, .message = MoveTemp(message)});
        return ioj::err<FLevelLoadResult>(MoveTemp(errors));
    }};
    if (has_level()) {
        return fail(ELevelLoadErrorCode::InvalidLevelState, TEXT("A level is already initialized"));
    }

    auto* const world{GetWorld()};
    if (!IsValid(world)) {
        return fail(ELevelLoadErrorCode::InvalidWorld, TEXT("Presentation world is invalid"));
    }

    if (!IsValid(level_config_)) {
        return fail(ELevelLoadErrorCode::InvalidLevelConfig,
                    TEXT("Level configuration is invalid"));
    }

    std::optional<FLevelVisualLoad> visual;
    if (is_presentation_enabled()) {
        auto* const controller{world->GetFirstPlayerController()};
        if (!IsValid(controller)) {
            return fail(ELevelLoadErrorCode::MissingInfrastructure,
                        TEXT("Visual level requires a player controller"));
        }

        if (!presentation_host_.components().is_valid()) {
            return fail(ELevelLoadErrorCode::MissingInfrastructure,
                        TEXT("Presentation infrastructure is incomplete"));
        }

        visual.emplace(*controller);
    }

    auto loaded{FLevelLoader::load({.world = *world,
                                    .config = *level_config_,
                                    .player_frame = frame.player,
                                    .camera = frame.camera,
                                    .player = player_ship_,
                                    .visual = visual})};
    if (!loaded) {
        return loaded;
    }

    TArray<FString> messages;
    level_config_->get_validation_errors(
        messages, is_presentation_enabled(), level.setup.presentation);
    if (!messages.IsEmpty()) {
        return fail(ELevelLoadErrorCode::InvalidLevelConfig, FString::Join(messages, TEXT("\n")));
    }

    if (is_presentation_enabled()) {
        for (TActorIterator<AGpuStarfieldActor> actor{world}; actor; ++actor) {
            actor->set_starfield_settings(level.setup.starfield);
        }
    }

    status_ = frame.status;
    grid_ = level.grid;
    collision_visualization_ = level.setup.presentation.collision_visualization;
    refresh_collision_grid_visualization();
    if (is_presentation_enabled()) {
        presentation_host_.initialise(
            level_config_->get_visual_config(level.setup),
            IsValid(player_ship_)
                ? TOptional<FPlayerPresentationResources>{player_ship_
                                                              ->get_presentation_resources()}
                : NullOpt,
            level.setup.control_context,
            level.radii,
            frame);
        explosion_renderer_->submit(level.explosion_configurations, {});
        if (IsValid(player_ship_) && !frame.camera) {
            visual->controller.Possess(player_ship_);
        }
    }

    UE_LOG(LogSandbox, Display, TEXT("Level ready: %s"), *to_fstring(level.setup.source_path));
    return {};
}
/* **************************************** */
// Presentation integration
/* **************************************** */
void ALevelPresentationActor::bind_presentation_components() {
    presentation_host_.bind_components({.lasers = laser_instances_,
                                        .capital_ships = capital_instances_,
                                        .fighters = fighter_instances_,
                                        .turrets = turret_instances_,
                                        .mines = mine_instances_,
                                        .missiles = missile_instances_,
                                        .sparks = spark_renderer_,
                                        .explosions = explosion_renderer_,
                                        .soft_targets = soft_target_instances_,
                                        .collision_grid = collision_grid_visualization});
}
void ALevelPresentationActor::refresh_collision_grid_visualization() {
    TOptional<FCollisionGridVisualizationSettings> settings;
    if ((collision_overlays_.grid || collision_overlays_.bounds) && is_presentation_enabled() &&
        IsValid(level_config_) && has_level()) {
        auto const grid{grid_};
        settings.Emplace(FCollisionGridVisualizationSettings{
            .grid = grid,
            .line_colour = FLinearColor{to_unreal(collision_visualization_.line_colour)},
            .line_thickness = collision_visualization_.line_thickness,
            .visibility = collision_overlays_,
        });
    }

    presentation_host_.configure_collision_grid(MoveTemp(settings));
}

/* **************************************** */
// Simulation state
/* **************************************** */
void ALevelPresentationActor::present_level(double const delta_seconds,
                                            presentation::LevelFrame const& frame) {
    check(has_level());
    status_ = frame.status;
    if (IsValid(player_ship_) && frame.player) {
        player_ship_->present_player(frame.player->velocity);
    }

    presentation_host_.tick(delta_seconds, frame);
}

} // namespace ioj
