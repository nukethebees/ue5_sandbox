#include "SpaceGamePresentation/presentation/HUDManager.h"

#include "SpaceGamePresentation/entities/TestTeamVisualData.h"
#include "SpaceGamePresentation/presentation/widgets/ShipHudWidget.h"
#include "SpaceGamePresentation/presentation/widgets/SimulationHudWidget.h"
#include <ioj/sim/entities/entity_type.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/support/logging/PresentationLogCategories.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Blueprint/WidgetLayoutLibrary.h>
#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <GameFramework/PlayerController.h>
#include <Materials/MaterialInterface.h>
#include <ProfilingDebugging/CountersTrace.h>
#include <ProfilingDebugging/CpuProfilerTrace.h>

#include <algorithm>
#include <span>

TRACE_DECLARE_INT_COUNTER(SandboxEntityOverlayCandidateCount,
                          TEXT("Sandbox/EntityOverlay/CandidateCount"));
TRACE_DECLARE_INT_COUNTER(SandboxEntityOverlayInvalidHealthCount,
                          TEXT("Sandbox/EntityOverlay/InvalidHealthCount"));
TRACE_DECLARE_INT_COUNTER(SandboxEntityOverlayUploadBytes,
                          TEXT("Sandbox/EntityOverlay/UploadBytes"));

namespace ioj {
void FHUDManager::initialise(std::span<presentation::AgentDisplayBatch const> batches,
                             sim::EntityCounts const& entity_counts,
                             std::optional<presentation::PlayerFrame> const& player,
                             sim::EntityTypeRadii const& radii,
                             FLevelVisualConfig const& level_config,
                             UInstancedStaticMeshComponent* const soft_target_instances) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::initialise);
    model_.initialise(entity_counts, player);
    entity_radii_ = radii;
    entity_overlay_settings_ =
        presentation::sanitize_entity_overlay_settings(level_config.presentation.entity_overlay);
    auto const& overlay{entity_overlay_settings_};
    soft_target_instances_ = soft_target_instances;
    auto const& resources{level_config.entity_overlay.soft_target};
    configure_world_soft_target_renderer(resources.mesh, resources.material);

    auto const fighter_radius{radii[sim::EntityType::Fighter]};
    auto const capital_radius{radii[sim::EntityType::CapitalShip]};
    entity_overlay_style_ = {
        .bar_size_pixels = FVector2f{ioj::to_unreal(overlay.bar_size_pixels)},
        .screen_offset_pixels = FVector2f{ioj::to_unreal(overlay.screen_offset_pixels)},
        .minimum_world_radius = FMath::Min(fighter_radius, capital_radius),
        .maximum_world_radius = FMath::Max(fighter_radius, capital_radius),
        .minimum_bar_scale = overlay.minimum_bar_scale,
        .maximum_bar_scale = overlay.maximum_bar_scale,
        .inset_pixels = overlay.inset_pixels,
        .maximum_inset_height_ratio = overlay.maximum_inset_height_ratio,
        .background_color = level_config.entity_overlay.background_color,
        .fill_color = level_config.entity_overlay.fill_color,
    };
    auto native_colours = [](UTestTeamVisualData const* data) {
        auto const colours{UTestTeamVisualData::build_team_colour_cache(data)};
        TeamArray<ui::Color4f> result;
        constexpr auto count{enum_count<Team>()};
        for (std::size_t index{}; index < count; ++index) {
            auto const colour{colours[static_cast<ETestTeam>(index)]};
            result[static_cast<Team>(index)] = {colour.R, colour.G, colour.B, colour.A};
        }
        return result;
    };
    entity_overlay_team_colours_ = {
        .capital_ship = native_colours(level_config.capital_ships.team_visual_data),
        .fighter = native_colours(level_config.fighters.team_visual_data),
        .turret = native_colours(level_config.turrets.team_visual_data)};
    entity_overlay_maximum_health_ = level_config.health_maximums;

    for (auto& registration : registered_huds_) {
        auto* const hud{registration.hud.Get()};
        check(IsValid(hud));
        hud->set_entity_overlay_style(entity_overlay_style_);
        hud->set_entity_overlay_frame_store(registration.entity_overlay_frame_store);
        registration.soft_targets = {};
        synchronise_hud(*hud);
    }
    update_entity_overlays(batches, player, 0.f);
}
void FHUDManager::deactivate() {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::deactivate);
    TRACE_COUNTER_SET(SandboxEntityOverlayCandidateCount, 0);
    TRACE_COUNTER_SET(SandboxEntityOverlayInvalidHealthCount, 0);
    TRACE_COUNTER_SET(SandboxEntityOverlayUploadBytes, 0);
    clear_world_soft_targets();
    soft_target_instances_.Reset();
    for (auto const& registration : registered_huds_) {
        if (auto* const hud{registration.hud.Get()}) {
            hud->set_entity_overlay_frame_store({});
        }
    }
    registered_huds_.Reset();
    model_.deactivate();
    sample_on_next_frame_ = false;
}

void FHUDManager::advance(double const dt,
                          std::span<presentation::AgentDisplayBatch const> batches,
                          sim::EntityCounts const& entity_counts,
                          std::optional<presentation::PlayerFrame> const& player) {
    if (!model_.active()) {
        return;
    }
    auto const changes{sample_on_next_frame_ ? model_.force_sample(entity_counts, player)
                                             : model_.advance(dt, entity_counts, player)};
    sample_on_next_frame_ = false;
    update_huds(changes);
    update_entity_overlays(batches, player, static_cast<float>(dt));
}
void FHUDManager::register_hud(USimulationHudWidget& hud) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::register_hud);
    check(IsValid(&hud));
    check(!registered_huds_.ContainsByPredicate(
        [&hud](FRegisteredHud const& existing) { return existing.hud.Get() == &hud; }));

    auto& registration{registered_huds_.Emplace_GetRef()};
    registration.hud = &hud;
    registration.entity_overlay_frame_store =
        MakeShared<FEntityOverlayFrameStore, ESPMode::ThreadSafe>();
    if (model_.active()) {
        hud.set_entity_overlay_style(entity_overlay_style_);
        hud.set_entity_overlay_frame_store(registration.entity_overlay_frame_store);
        synchronise_hud(hud);
        sample_on_next_frame_ = true;
    }
}
void FHUDManager::unregister_hud(USimulationHudWidget& hud) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::unregister_hud);
    check(IsValid(&hud));

    auto const index{registered_huds_.IndexOfByPredicate(
        [&hud](FRegisteredHud const& existing) { return existing.hud.Get() == &hud; })};
    check(index != INDEX_NONE);
    hud.set_entity_overlay_frame_store({});
    if (hud.IsA<UShipHudWidget>()) {
        clear_world_soft_targets();
    }
    registered_huds_.RemoveAt(index);
}

void FHUDManager::update_entity_overlays(std::span<presentation::AgentDisplayBatch const> batches,
                                         std::optional<presentation::PlayerFrame> const& player,
                                         float const delta_seconds) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::update_entity_overlays);
    clear_world_soft_targets();
    bool rendered_world_targets{};
    for (auto& registration : registered_huds_) {
        auto* const hud{registration.hud.Get()};
        check(IsValid(hud));

        auto& store{*registration.entity_overlay_frame_store};
        auto& frame{store.next()};
        FEntityOverlayView view;
        if (!hud->try_get_entity_overlay_view(view)) {
            frame.instances.clear();
            store.publish();
            registration.soft_targets = {};
            continue;
        }

        auto const result{
            presentation::collect_entity_overlay_instances(batches,
                                                           entity_radii_,
                                                           entity_overlay_team_colours_,
                                                           entity_overlay_maximum_health_,
                                                           Vector3f{view.camera_origin},
                                                           entity_overlay_settings_.maximum_range,
                                                           frame.instances)};
        store.publish();
        if (!rendered_world_targets && player && player->health.is_alive() &&
            hud->IsA<UShipHudWidget>()) {
            update_world_soft_targets(batches, *player, view, registration, delta_seconds);
            rendered_world_targets = true;
        } else {
            registration.soft_targets = {};
        }

        TRACE_COUNTER_SET(SandboxEntityOverlayCandidateCount, result.candidate_count);
        TRACE_COUNTER_SET(SandboxEntityOverlayInvalidHealthCount, result.invalid_health_count);
        TRACE_COUNTER_SET(SandboxEntityOverlayUploadBytes,
                          static_cast<int64>(result.candidate_count) *
                              sizeof(ui::entity_overlay::Instance));
    }
}

void FHUDManager::configure_world_soft_target_renderer(UStaticMesh* const mesh,
                                                       UMaterialInterface* const material) {
    auto* const instances{soft_target_instances_.Get()};
    check(IsValid(instances));

    instances->ClearInstances();
    instances->SetVisibility(false);
    soft_target_mesh_vertical_radius_ = 0.0f;
    if (!IsValid(mesh) || !IsValid(material)) {
        UE_LOG(LogSandboxUI,
               Error,
               TEXT("FHUDManager: World soft-target mesh or material is invalid."));
        return;
    }

    instances->SetMobility(EComponentMobility::Movable);
    instances->SetStaticMesh(mesh);
    auto const material_count{instances->GetNumMaterials()};
    for (int32 material_index{0}; material_index < material_count; ++material_index) {
        instances->SetMaterial(material_index, material);
    }
    instances->SetNumCustomDataFloats(soft_target_world::custom_data_count);
    instances->SetCanEverAffectNavigation(false);
    instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    instances->SetGenerateOverlapEvents(false);
    instances->SetCastShadow(false);
    instances->SetAffectDistanceFieldLighting(false);
    instances->SetReceivesDecals(false);
    instances->SetRemoveSwap();

    soft_target_mesh_vertical_radius_ = static_cast<float>(mesh->GetBounds().BoxExtent.Y);
    if (soft_target_mesh_vertical_radius_ <= UE_SMALL_NUMBER) {
        UE_LOG(LogSandboxUI,
               Error,
               TEXT("FHUDManager: World soft-target mesh has no vertical extent."));
        return;
    }
    instances->SetVisibility(true);
}

void FHUDManager::clear_world_soft_targets() {
    if (auto* const instances{soft_target_instances_.Get()};
        IsValid(instances) && instances->GetInstanceCount() > 0) {
        instances->ClearInstances();
    }
}

void
    FHUDManager::update_world_soft_targets(std::span<presentation::AgentDisplayBatch const> batches,
                                           presentation::PlayerFrame const& player,
                                           FEntityOverlayView const& view,
                                           FRegisteredHud& registration,
                                           float const delta_seconds) {
    auto* const instances{soft_target_instances_.Get()};
    if (!IsValid(instances) || !instances->IsVisible()) {
        return;
    }

    auto* const controller{registration.hud->GetOwningPlayer()};
    check(IsValid(controller));
    FVector camera_location{};
    FRotator camera_rotation{};
    controller->GetPlayerViewPoint(camera_location, camera_rotation);

    FRotationMatrix const camera_axes{camera_rotation};
    auto const camera_up{camera_axes.GetUnitAxis(EAxis::Z)};
    presentation::SoftTargetContext context{
        .view = {.camera_origin = Vector3f{view.camera_origin},
                 .minimum = Vector2f{FVector2f{view.view_rect.Min}},
                 .size = Vector2f{FVector2f{view.view_rect.Size()}}},
        .aim_origin = Vector3f{player.middle_socket.location},
        .aim_direction = Vector3f{player.middle_socket.forward()},
        .camera_right = Vector3f{camera_axes.GetUnitAxis(EAxis::Y)},
        .camera_up = Vector3f{camera_up},
        .player_team = player.team,
        .effective_weapon_range = player.weapon_range,
        .maximum_overlay_range = entity_overlay_settings_.maximum_range};
    for (std::size_t row{}; row < 4; ++row) {
        std::copy_n(view.view_projection.M[row], 4, context.view.view_projection[row].begin());
    }

    auto const& settings{entity_overlay_settings_.soft_target};
    auto const selected{presentation::select_soft_target(
        batches, entity_radii_, context, settings, registration.soft_targets.current_target())};
    auto const markers{
        registration.soft_targets.advance(batches,
                                          selected,
                                          {NonNegativeFinite<float>::make(delta_seconds),
                                           settings.pulse_duration,
                                           settings.fade_out_duration})};

    auto const neutral_colour{registration.hud->get_soft_target_neutral_colour()};
    auto const in_range_colour{registration.hud->get_soft_target_in_range_colour()};
    FWorldSoftTargetCustomDataBuffer custom_data;
    for (auto const& marker : markers) {
        add_world_soft_target(marker,
                              camera_location,
                              camera_up,
                              neutral_colour,
                              in_range_colour,
                              custom_data);
    }
    if (!custom_data.IsEmpty()) {
        auto const count{instances->GetInstanceCount()};
        check(custom_data.Num() == count * soft_target_world::custom_data_count);
        if (!instances->SetCustomData(0, count - 1, custom_data, true)) {
            UE_LOG(
                LogSandboxUI, Error, TEXT("FHUDManager: Failed to upload world soft-target data."));
        }
    }
}

void FHUDManager::add_world_soft_target(presentation::SoftTargetMarker const& marker,
                                        FVector const camera_location,
                                        FVector const camera_up,
                                        FLinearColor const neutral_colour,
                                        FLinearColor const in_range_colour,
                                        FWorldSoftTargetCustomDataBuffer& custom_data) {
    auto* const instances{soft_target_instances_.Get()};
    check(IsValid(instances));
    auto const visual{
        presentation::make_world_soft_target_visual(marker,
                                                    entity_overlay_settings_.soft_target,
                                                    soft_target_mesh_vertical_radius_,
                                                    {neutral_colour.R, neutral_colour.G, neutral_colour.B, neutral_colour.A},
                                                    {in_range_colour.R, in_range_colour.G, in_range_colour.B, in_range_colour.A})};
    if (!visual) {
        return;
    }

    FVector const location{to_unreal(marker.location)};
    auto const facing_direction{(camera_location - location).GetSafeNormal()};
    if (facing_direction.IsNearlyZero()) {
        return;
    }
    auto const rotation{FRotationMatrix::MakeFromZY(facing_direction, camera_up).ToQuat()};
    FTransform const transform{rotation, location, FVector{visual->scale}};
    auto const instance_index{instances->AddInstance(transform, true)};
    if (instance_index == INDEX_NONE) {
        UE_LOG(LogSandboxUI, Error, TEXT("FHUDManager: Failed to add world soft-target instance."));
        return;
    }

    check(custom_data.Num() == instance_index * soft_target_world::custom_data_count);
    float instance_custom_data[soft_target_world::custom_data_count]{};
    instance_custom_data[soft_target_world::color_red_index] = visual->colour.r;
    instance_custom_data[soft_target_world::color_green_index] = visual->colour.g;
    instance_custom_data[soft_target_world::color_blue_index] = visual->colour.b;
    instance_custom_data[soft_target_world::opacity_index] = visual->colour.a;
    instance_custom_data[soft_target_world::pulse_index] = visual->pulse;
    instance_custom_data[soft_target_world::range_alpha_index] = visual->range_alpha;
    custom_data.Append(instance_custom_data, soft_target_world::custom_data_count);
}

void FHUDManager::update_huds(presentation::HudChanges const& changes) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::update_huds);
    for (auto const& registration : registered_huds_) {
        auto* const hud{registration.hud.Get()};
        check(IsValid(hud));
        if (changes.entity_counts()) {
            update_entity_count_hud(*hud);
        }

        auto* const ship{Cast<UShipHudWidget>(hud)};
        auto const& data{model_.player_data()};
        if (!ship || !data) {
            continue;
        }
        if (changes.player_status()) {
            ship->set_health({data->health.health.value(), data->health.max_health.value()});
        }
        if (changes.player_flight()) {
            update_crosshair(*ship, data->aim_socket);
        }
    }
}

void FHUDManager::synchronise_hud(USimulationHudWidget& hud) const {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::synchronise_hud);
    check(IsValid(&hud));

    update_entity_count_hud(hud);
    auto* const ship_hud{Cast<UShipHudWidget>(&hud)};
    if (!IsValid(ship_hud)) {
        return;
    }
    if (auto const& data{model_.player_data()}) {
        ship_hud->set_health({data->health.health.value(), data->health.max_health.value()});
        update_crosshair(*ship_hud, data->aim_socket);
    } else {
        ship_hud->set_crosshair_widget_visibility(ESlateVisibility::Collapsed);
    }
}

void FHUDManager::update_entity_count_hud(USimulationHudWidget& hud) const {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::update_entity_count_hud);
    hud.set_entity_counts(model_.entity_count_data());
}
void FHUDManager::update_crosshair(UShipHudWidget& hud, Transform3d const& aim_socket) const {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FHUDManager::update_crosshair);
    hud.set_crosshair_widget_visibility(ESlateVisibility::Visible);
    auto* const controller{hud.GetOwningPlayer()};
    check(IsValid(controller));

    auto const& distances{hud.get_crosshair_distances()};
    auto const direction{aim_socket.forward()};
    auto const near_world_position{aim_socket.location + direction * distances.near};
    auto const far_world_position{aim_socket.location + direction * distances.far};
    FVector2d near_screen_position{};
    FVector2d far_screen_position{};
    constexpr bool player_viewport_relative{false};
    if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(controller,
                                                                    to_unreal(near_world_position),
                                                                    near_screen_position,
                                                                    player_viewport_relative)) {
        UE_LOG(
            LogSandboxUI, Warning, TEXT("FHUDManager: Failed to project near crosshair position."));
    }
    if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(controller,
                                                                    to_unreal(far_world_position),
                                                                    far_screen_position,
                                                                    player_viewport_relative)) {
        UE_LOG(
            LogSandboxUI, Warning, TEXT("FHUDManager: Failed to project far crosshair position."));
    }
    hud.set_crosshair_positions(near_screen_position, far_screen_position);
}

}
