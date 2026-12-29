#include "SpaceGame/presentation/LevelPresentationActor.h"

#include <ioj/presentation/observer_camera.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGame/UnrealToIojMessages.h>
#include <SpaceGamePresentation/support/logging/SandboxLogCategories.h>
#include <SpaceGameRendering/SparkRendererComponent.h>

#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/TransformConversion.h>
#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>
#include <SandboxShaders/GpuStarfield/GpuStarfieldActor.h>

#include <Camera/CameraActor.h>
#include <Components/InstancedStaticMeshComponent.h>
#include <Components/SceneComponent.h>
#include <Engine/World.h>
#include <GameFramework/PlayerController.h>
#include <Kismet/GameplayStatics.h>
#include <SandboxISMCComponent.h>

namespace ioj {
namespace {
void destroy_level_actor(AActor* actor) {
    if (IsValid(actor) && !actor->IsActorBeingDestroyed()) {
        actor->Destroy();
    }
}
}

/* **************************************** */
// World and level lifecycle
/* **************************************** */
ALevelPresentationActor::ALevelPresentationActor() {
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Static);

    laser_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Lasers"));
    laser_instances_->SetupAttachment(RootComponent);
    laser_instances_->SetMobility(EComponentMobility::Movable);

    spark_renderer_ = CreateDefaultSubobject<USparkRendererComponent>(TEXT("Sparks"));
    spark_renderer_->SetupAttachment(RootComponent);
    spark_renderer_->SetMobility(EComponentMobility::Static);

    explosion_renderer_ =
        CreateDefaultSubobject<UExplosionEffectRendererComponent>(TEXT("Explosions"));
    explosion_renderer_->SetupAttachment(RootComponent);
    explosion_renderer_->SetMobility(EComponentMobility::Movable);

    capital_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CapitalShips"));
    capital_instances_->SetupAttachment(RootComponent);
    capital_instances_->SetMobility(EComponentMobility::Static);

    fighter_instances_ = CreateDefaultSubobject<USandboxISMCComponent>(TEXT("Fighters"));
    fighter_instances_->SetupAttachment(RootComponent);
    fighter_instances_->SetMobility(EComponentMobility::Movable);

    turret_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Turrets"));
    turret_instances_->SetupAttachment(RootComponent);
    turret_instances_->SetMobility(EComponentMobility::Static);

    mine_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Mines"));
    missile_instances_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Missiles"));
    for (auto* component : {mine_instances_.Get(), missile_instances_.Get()}) {
        component->SetupAttachment(RootComponent);
        component->SetMobility(EComponentMobility::Static);
        component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        component->SetGenerateOverlapEvents(false);
        component->SetCanEverAffectNavigation(false);
    }

    soft_target_instances_ =
        CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SoftTargets"));
    soft_target_instances_->SetupAttachment(RootComponent);
    soft_target_instances_->SetMobility(EComponentMobility::Movable);

    presentation_host_.bind_components({.lasers = laser_instances_,
                                        .capital_ships = capital_instances_,
                                        .fighters = fighter_instances_,
                                        .turrets = turret_instances_,
                                        .mines = mine_instances_,
                                        .missiles = missile_instances_,
                                        .sparks = spark_renderer_,
                                        .explosions = explosion_renderer_,
                                        .soft_targets = soft_target_instances_});
}

void ALevelPresentationActor::report_world_ready() {
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    level_config_ = s7_level_config::load_canonical();
    if (!HasActorBegunPlay() || !IsValid(level_config_) ||
        !IsValid(GetWorld()->GetFirstPlayerController())) {
        unreal_to_ioj_messages().level_initialized(
            "Level world requires a started presentation actor, "
            "runtime config and player controller");
        return;
    }

    unreal_to_ioj_messages().level_world_ready(*this);
#endif
}

void ALevelPresentationActor::EndPlay(EEndPlayReason::Type const end_play_reason) {
    release_level();
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    unreal_to_ioj_messages().release_world(*this);
#endif
    Super::EndPlay(end_play_reason);
}

void ALevelPresentationActor::release_level() {
    if (is_presentation_enabled()) {
        presentation_host_.reset();
    }
    presentation_mode_.Reset();

    if (IsValid(player_ship_)) {
        player_ship_->clear_player_frame();
    }

    auto* const world{GetWorld()};
    if (IsValid(world) && !world->bIsTearingDown) {
        if (IsValid(observer_camera_)) {
            if (auto* const controller{world->GetFirstPlayerController()}; IsValid(controller)) {
                controller->SetViewTarget(controller);
            }
        }

        destroy_level_actor(observer_camera_);
        destroy_level_actor(player_ship_);
        destroy_level_actor(starfield_);
    }

    observer_camera_ = nullptr;
    player_ship_ = nullptr;
    starfield_ = nullptr;
}

/* **************************************** */
// Level initialization
/* **************************************** */
auto ALevelPresentationActor::initialize_level(presentation::LevelInit const& level,
                                               presentation::LevelFrame const& frame)
    -> std::expected<void, FString> {
    if (has_level()) {
        return std::unexpected{FString{TEXT("A level is already initialized")}};
    }

    auto* const world{GetWorld()};
    if (!IsValid(world) || world->bIsTearingDown) {
        return std::unexpected{FString{TEXT("Presentation world is invalid")}};
    }

    if (!IsValid(level_config_)) {
        return std::unexpected{FString{TEXT("Level configuration is invalid")}};
    }

    auto const mode{level.setup.presentation_mode};
    TArray<FString> messages;
    level_config_->get_validation_errors(
        messages, mode == levels::PresentationMode::Visual, level.setup.presentation);
    if (!messages.IsEmpty()) {
        return std::unexpected{FString::Join(messages, TEXT("\n"))};
    }

    if (mode == levels::PresentationMode::SimulationOnly) {
        presentation_mode_.Emplace(mode);
        return {};
    }

    auto* const controller{world->GetFirstPlayerController()};
    if (!IsValid(controller)) {
        return std::unexpected{FString{TEXT("Visual level requires a player controller")}};
    }

    if (!frame.player && !frame.camera) {
        return std::unexpected{FString{TEXT("Playerless level requires an initial camera")}};
    }

    TOptional<FPlayerPresentationResources> player_resources;
    if (frame.player) {
        if (!IsValid(level_config_->player_ship_class)) {
            return std::unexpected{FString{TEXT("Player ship class is invalid")}};
        }

        auto const transform{to_unreal(frame.player->transform)};
        player_ship_ =
            world->SpawnActorDeferred<ATestSpaceShip>(level_config_->player_ship_class, transform);
        if (!IsValid(player_ship_)) {
            return std::unexpected{FString{TEXT("Failed to begin spawning the player")}};
        }

        player_ship_->AutoPossessPlayer = EAutoReceiveInput::Disabled;
        player_ship_->present_player(frame.player->velocity);
        if (!IsValid(UGameplayStatics::FinishSpawningActor(player_ship_, transform))) {
            return std::unexpected{FString{TEXT("Failed to finish spawning the player")}};
        }

        player_resources.Emplace(player_ship_->get_presentation_resources());
    }

    if (frame.camera) {
        observer_camera_ = world->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
                                                           to_unreal(frame.camera->transform));
        if (!IsValid(observer_camera_)) {
            return std::unexpected{FString{TEXT("Failed to spawn the observer camera")}};
        }

        controller->SetViewTarget(observer_camera_);
    }

    starfield_ = world->SpawnActor<AGpuStarfieldActor>();
    if (!IsValid(starfield_)) {
        return std::unexpected{FString{TEXT("Failed to spawn the starfield")}};
    }

    starfield_->set_starfield_settings(level.setup.starfield);
    presentation_mode_.Emplace(mode);

    presentation_host_.initialise(level_config_->get_visual_config(level.setup),
                                  MoveTemp(player_resources),
                                  level.setup.control_context,
                                  level.radii,
                                  frame);
    explosion_renderer_->submit(level.explosion_configurations, {});
    if (!frame.camera) {
        controller->Possess(player_ship_);
    }

    UE_LOG(LogSandbox, Display, TEXT("Level ready: %s"), *to_fstring(level.setup.source_path));
    return {};
}

/* **************************************** */
// Presentation integration
/* **************************************** */
void ALevelPresentationActor::present_level(double const delta_seconds,
                                            presentation::LevelFrame const& frame) {
    check(has_level());
    if (!is_presentation_enabled()) {
        return;
    }

    if (IsValid(observer_camera_) && frame.camera) {
        observer_camera_->SetActorTransform(to_unreal(frame.camera->transform));
    }

    if (IsValid(player_ship_) && frame.player) {
        player_ship_->present_player(frame.player->velocity);
    }

    presentation_host_.tick(delta_seconds, frame);
}

#if !UE_BUILD_SHIPPING
void ALevelPresentationActor::apply_space_dust_debug_preset(FStringView preset) {
    if (IsValid(player_ship_)) {
        player_ship_->apply_space_dust_debug_preset(preset);
    }
}
#endif

} // namespace ioj
