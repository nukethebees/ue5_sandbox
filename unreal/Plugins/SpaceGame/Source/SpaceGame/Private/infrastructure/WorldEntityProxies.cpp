#include "SpaceGame/infrastructure/WorldEntityProxies.h"

#include <SpaceGame/editor/RangePreview.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#if WITH_EDITOR
#include <ioj/settings/settings_values.h>
#include <ioj/sim/infrastructure/power_node_mode.h>

#include <SandboxCoreEngine/VectorConversion.h>
#endif

#include <Components/StaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <UObject/UnrealType.h>

namespace ioj {
auto AMineProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.mine;
}

#if WITH_EDITOR
bool AMineProxy::CanEditChange(FProperty const* property) const {
    return Super::CanEditChange(property) && property->GetFName() != TEXT("team");
}
#endif

auto AAsteroidProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.asteroid;
}

#if WITH_EDITOR
bool AAsteroidProxy::CanEditChange(FProperty const* property) const {
    return Super::CanEditChange(property) && property->GetFName() != TEXT("team");
}
#endif

APowerNodeProxy::APowerNodeProxy() {
#if WITH_EDITORONLY_DATA
    auto const create_range_preview{[this](FName name) {
        auto* component{CreateEditorOnlyDefaultSubobject<UStaticMeshComponent>(name)};
        if (component) {
            component->SetupAttachment(RootComponent);
            editor::configure_range_preview(*component);
        }

        return component;
    }};
    supply_range_preview_ = create_range_preview(TEXT("SupplyRangePreview"));
    connection_range_preview_ = create_range_preview(TEXT("ConnectionRangePreview"));
#endif
}

auto APowerNodeProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return power_node_mode == EPowerNodeMode::Generator ? config.world_meshes.generator
                                                        : config.world_meshes.relay;
}

#if WITH_EDITOR
void APowerNodeProxy::refresh_range_previews(settings::SettingsValues const& settings,
                                             FLinearColor const& colour) {
    auto const& geometry{settings.entity_geometry};
    auto const mode{power_node_mode == EPowerNodeMode::Generator ? sim::PowerNodeMode::Generator
                                                                 : sim::PowerNodeMode::Relay};
    auto const& socket{mode == sim::PowerNodeMode::Generator ? geometry.generator_power_out_socket
                                                             : geometry.relay_power_out_socket};
    auto const centre{GetActorTransform().TransformPositionNoScale(to_unreal(socket.location))};
    auto const alpha{settings.presentation.range_preview.alpha};

    if (supply_range_preview_) {
        editor::update_range_preview(*supply_range_preview_,
                                     centre,
                                     supply_range.Get(settings.economy.default_supply_range(mode)),
                                     colour,
                                     alpha,
                                     show_supply_range);
    }

    if (connection_range_preview_) {
        editor::update_range_preview(*connection_range_preview_,
                                     centre,
                                     connection_range.Get(settings.economy.connection_range),
                                     colour,
                                     alpha,
                                     show_connection_range);
    }
}
#endif

auto APointsFactoryProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.points_factory;
}

auto AResourceBuildingProxy::preview_mesh(USpaceGameLevelConfig const& config) const
    -> UStaticMesh* {
    return resource_building_mode == EResourceBuildingMode::Consumer ? config.world_meshes.consumer
                                                                     : config.world_meshes.producer;
}

auto ATransportProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.transport;
}

auto AMissilePlatformProxy::preview_mesh(USpaceGameLevelConfig const& config) const
    -> UStaticMesh* {
    return config.world_meshes.missile_platform;
}

}
