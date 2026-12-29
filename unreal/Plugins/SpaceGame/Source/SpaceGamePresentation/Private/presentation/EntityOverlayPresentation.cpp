#include "SpaceGamePresentation/presentation/EntityOverlayPresentation.h"

#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/support/logging/SandboxLogCategories.h>
#include <SpaceGameRendering/ColourConversion.h>
#include <SpaceGameRendering/EntityOverlay/EntityOverlayRenderer.h>

#include <SandboxCore/SrgbColourConversion.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <CanvasItem.h>
#include <CanvasTypes.h>
#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/GameViewportClient.h>
#include <Engine/LocalPlayer.h>
#include <Engine/StaticMesh.h>
#include <Engine/TextureRenderTarget2D.h>
#include <Engine/World.h>
#include <Materials/MaterialInterface.h>
#include <RHIGlobals.h>
#include <SceneView.h>
#include <TextureResource.h>

#include <algorithm>
#include <span>
namespace ioj {
void FEntityOverlayPresentation::initialise(sim::EntityTypeRadii const& radii,
                                            FLevelVisualConfig const& level_config,
                                            UInstancedStaticMeshComponent* instances,
                                            levels::ControlContext context) {
    context_ = context;
    if (context != levels::ControlContext::Player && context != levels::ControlContext::Observer) {
        return;
    }
    store_ = MakeShared<FEntityOverlayFrameStore, ESPMode::ThreadSafe>();
    entity_radii_ = radii;
    auto const team_colours = make_team_colours(level_config.presentation.team_colours);
    entity_overlay_settings_ =
        presentation::sanitize_entity_overlay_settings(level_config.presentation.entity_overlay);
    auto const& overlay{entity_overlay_settings_};
    soft_target_neutral_colour_ =
        to_native(FLinearColor{to_unreal(overlay.soft_target.neutral_colour)});
    soft_target_in_range_colour_ =
        to_native(FLinearColor{to_unreal(overlay.soft_target.in_range_colour)});
    auto const& resources{level_config.entity_overlay.soft_target};
    configure_world_soft_target_renderer(instances, resources.mesh, resources.material);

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
        .background_color = FLinearColor{to_unreal(overlay.background_colour)},
        .fill_color = FLinearColor{to_unreal(overlay.fill_colour)},
    };
    TeamArray<ui::Color4f> colours;
    for (auto const team : EnumTraits<Team>::values) {
        colours[team] = to_native(team_colours[team]);
    }
    entity_overlay_team_colours_ = {colours, colours, colours};
    entity_overlay_maximum_health_ = level_config.health_maximums;
}
void FEntityOverlayPresentation::update(UInstancedStaticMeshComponent* instances,
                                        presentation::LevelFrame const& frame,
                                        float delta_seconds) {
    if (!store_) {
        return;
    }
    if (instances->GetInstanceCount()) {
        instances->ClearInstances();
    }
    view_ = {};
    auto* local{instances->GetWorld()->GetFirstLocalPlayerFromController()};
    auto* viewport{local && local->ViewportClient ? local->ViewportClient->Viewport : nullptr};
    FSceneViewProjectionData data;
    if (!viewport || !local->GetProjectionData(viewport, data) || !data.IsValidViewRectangle()) {
        targets_ = {};
        return;
    }
    view_ = {FVector3f{data.ViewOrigin},
             FMatrix44f{data.ViewRotationMatrix * data.ProjectionMatrix},
             data.GetConstrainedViewRect(),
             viewport->GetSizeXY()};
    auto const& view{view_};
    auto const batches{std::span{frame.agents}};
    auto& next{store_->next()};
    static_cast<void>(
        presentation::collect_entity_overlay_instances(batches,
                                                       entity_radii_,
                                                       entity_overlay_team_colours_,
                                                       entity_overlay_maximum_health_,
                                                       Vector3f{view.camera_origin},
                                                       entity_overlay_settings_.maximum_range,
                                                       next.instances));
    store_->publish();
    if (context_ != levels::ControlContext::Player || !frame.player || !instances->IsVisible()) {
        targets_ = {};
        return;
    }
    auto const& player{*frame.player};
    auto const camera_location{data.ViewOrigin};
    auto const camera_up{data.ViewRotationMatrix.GetColumn(1)};
    presentation::SoftTargetContext context{
        .view = {.camera_origin = Vector3f{view.camera_origin},
                 .minimum = Vector2f{FVector2f{view.view_rect.Min}},
                 .size = Vector2f{FVector2f{view.view_rect.Size()}}},
        .aim_origin = Vector3f{player.middle_socket.location},
        .aim_direction = Vector3f{player.middle_socket.forward()},
        .camera_right = Vector3f{data.ViewRotationMatrix.GetColumn(0)},
        .camera_up = Vector3f{camera_up},
        .player_team = player.team,
        .effective_weapon_range = player.weapon_range,
        .maximum_overlay_range = entity_overlay_settings_.maximum_range};
    for (std::size_t row{}; row < 4; ++row) {
        std::copy_n(view.view_projection.M[row], 4, context.view.view_projection[row].begin());
    }

    auto const& settings{entity_overlay_settings_.soft_target};
    auto const selected{presentation::select_soft_target(
        batches, entity_radii_, context, settings, targets_.current_target())};
    auto const markers{targets_.advance(batches,
                                        selected,
                                        {NonNegativeFinite<float>::make(delta_seconds),
                                         settings.pulse_duration,
                                         settings.fade_out_duration})};

    FWorldSoftTargetCustomDataBuffer custom_data;
    for (auto const& marker : markers) {
        add_world_soft_target(instances, marker, camera_location, camera_up, custom_data);
    }
    if (!custom_data.IsEmpty()) {
        auto const count{instances->GetInstanceCount()};
        check(custom_data.Num() == count * soft_target_world::custom_data_count);
        if (!instances->SetCustomData(0, count - 1, custom_data, true)) {
            UE_LOG(LogSandbox,
                   Error,
                   TEXT("FEntityOverlayPresentation: Failed to upload world soft-target data."));
        }
    }
}

void FEntityOverlayPresentation::configure_world_soft_target_renderer(
    UInstancedStaticMeshComponent* instances,
    UStaticMesh* const mesh,
    UMaterialInterface* const material) {
    check(IsValid(instances));

    instances->ClearInstances();
    instances->SetVisibility(false);
    soft_target_mesh_vertical_radius_ = 0.0f;
    if (!IsValid(mesh) || !IsValid(material)) {
        UE_LOG(LogSandbox,
               Error,
               TEXT("FEntityOverlayPresentation: World soft-target mesh or material is invalid."));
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
        UE_LOG(LogSandbox,
               Error,
               TEXT("FEntityOverlayPresentation: World soft-target mesh has no vertical extent."));
        return;
    }
    instances->SetVisibility(true);
}

void FEntityOverlayPresentation::add_world_soft_target(
    UInstancedStaticMeshComponent* instances,
    presentation::SoftTargetMarker const& marker,
    FVector const camera_location,
    FVector const camera_up,
    FWorldSoftTargetCustomDataBuffer& custom_data) {
    check(IsValid(instances));
    auto const visual{
        presentation::make_world_soft_target_visual(marker,
                                                    entity_overlay_settings_.soft_target,
                                                    soft_target_mesh_vertical_radius_,
                                                    soft_target_neutral_colour_,
                                                    soft_target_in_range_colour_)};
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
        UE_LOG(LogSandbox,
               Error,
               TEXT("FEntityOverlayPresentation: Failed to add world soft-target instance."));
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

void FEntityOverlayPresentation::draw(FCanvas& canvas,
                                      TObjectPtr<UTextureRenderTarget2D>& output) const {
    if (GUsingNullRHI || !view_.is_valid() || !store_ || store_->current().instances.empty()) {
        return;
    }
    auto const size{view_.output_size};
    if (!output || output->SizeX != size.X || output->SizeY != size.Y) {
        output = NewObject<UTextureRenderTarget2D>();
        output->ClearColor = FLinearColor::Transparent;
        output->InitCustomFormat(size.X, size.Y, PF_R8G8B8A8, true);
    }
    auto* resource{output->GameThread_GetRenderTargetResource()};
    if (!resource) {
        return;
    }
    FEntityOverlayRenderer{}.render(store_, view_, entity_overlay_style_, resource);
    FCanvasTileItem tile{FVector2D::ZeroVector, resource, FVector2D{size}, FLinearColor::White};
    tile.BlendMode = SE_BLEND_Translucent;
    canvas.DrawItem(tile);
}
}
