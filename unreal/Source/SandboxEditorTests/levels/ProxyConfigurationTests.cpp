#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGame/ships/capital/TestCapitalShipProxy.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <Components/ArrowComponent.h>
#include <Components/StaticMeshComponent.h>
#include <CQTest.h>
#include <Editor.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <Engine/World.h>

TEST_CLASS(ProxyConfiguration, "SandboxEditor.Authoring")
{
    UWorld* world{};
    ioj::USpaceGameLevelConfig* config{};

    BEFORE_EACH()
    {
        world = UWorld::CreateWorld(EWorldType::Editor, false);
        auto* const source{ioj::s7_level_config::load_canonical()};
        if (!TestRunner->TestNotNull(TEXT("Default config loads"), source)) {
            return;
        }
        config = DuplicateObject<ioj::USpaceGameLevelConfig>(source, world);
    }

    AFTER_EACH()
    {
        world->DestroyWorld(false);
        world = nullptr;
    }

    void invoke(AActor & actor, FName const function_name) {
        auto* const function{actor.FindFunction(function_name)};
        if (!TestRunner->TestNotNull(TEXT("Editor action exists"), function)) {
            return;
        }
        TestRunner->TestTrue(TEXT("Action remains available in Details"),
                             function->HasMetaData(TEXT("CallInEditor")));
        actor.ProcessEvent(function, nullptr);
    }

    TEST_METHOD(TurretApplyAllUsesAssignedResources)
    {
        auto* const first{world->SpawnActor<ioj::ATestStaticTurretsProxy>()};
        auto* const second{world->SpawnActor<ioj::ATestStaticTurretsProxy>()};
        first->SetActorLocationAndRotation(FVector{1000., 500., 200.}, FRotator{0., 90., 0.});
        second->SetActorLocationAndRotation(FVector{-500., 1000., 800.}, FRotator{90., 0., 0.});
        first->set_level_config_asset(config);
        ioj::settings::Settings settings;
        settings.turrets.detection_radius = 4321.f;
        settings.entity_definitions.turret.fire_point = {100.f, 200.f, 300.f};
        first->set_preview_settings(settings);
        auto const* settings{ioj::editor::scheme_preview_settings(world)};
        check(settings);
        second->weapon = ioj::ETurretWeapon::Beam;
        first->show_detection_range = true;
        first->show_weapon_reach = true;
        second->show_detection_range = true;
        auto* const mesh{NewObject<UStaticMesh>(config)};
        auto* const socket{NewObject<UStaticMeshSocket>(mesh)};
        socket->SocketName = TEXT("FirePoint");
        socket->RelativeLocation = {100., 200., 300.};
        socket->RelativeRotation = {20., 35., 0.};
        mesh->AddSocket(socket);
        config->turrets.mesh = mesh;
        FTransform const local_muzzle{
            socket->RelativeRotation, socket->RelativeLocation, socket->RelativeScale};
        invoke(*first, TEXT("apply_asset_configuration_to_all_instances"));
        for (auto* const proxy : {first, second}) {
            auto const* detection{CastChecked<UStaticMeshComponent>(
                proxy->GetDefaultSubobjectByName(TEXT("detection_range_preview")))};
            auto const* reach{CastChecked<UStaticMeshComponent>(
                proxy->GetDefaultSubobjectByName(TEXT("weapon_reach_preview")))};
            auto const beam{proxy == second};
            TestRunner->TestTrue(TEXT("Detection range is visible for the projectile turret"),
                                 detection->IsVisibleInEditor() == !beam);
            TestRunner->TestTrue(TEXT("Weapon reach is visible"), reach->IsVisibleInEditor());
            TestRunner->TestTrue(
                TEXT("Turret preview uses its selected weapon range"),
                FMath::IsNearlyEqual(
                    reach->Bounds.BoxExtent.X,
                    static_cast<double>(beam ? settings->turrets.beam.max_distance.get()
                                             : settings->turrets.laser.max_distance.get()),
                    0.1));
            auto const world_muzzle{local_muzzle * proxy->GetActorTransform()};
            TestRunner->TestTrue(TEXT("Weapon range is measured from the rotated FirePoint"),
                                 reach->GetComponentLocation().Equals(world_muzzle.GetLocation()));
            TestRunner->TestTrue(
                TEXT("Arrow follows the assigned FirePoint socket"),
                proxy->FindComponentByClass<UArrowComponent>()->GetComponentTransform().Equals(
                    world_muzzle));
            if (!beam) {
                TestRunner->TestTrue(
                    TEXT("Detection range stays at the actor origin"),
                    detection->GetComponentLocation().Equals(proxy->GetActorLocation()));
                TestRunner->TestTrue(
                    TEXT("Detection range uses the configured radius"),
                    FMath::IsNearlyEqual(detection->Bounds.BoxExtent.X,
                                         static_cast<double>(settings->turrets.detection_radius),
                                         0.1));
            }
        }
    }
};
