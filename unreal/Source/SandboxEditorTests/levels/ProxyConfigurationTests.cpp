#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <Components/ArrowComponent.h>
#include <Components/SphereComponent.h>
#include <CQTest.h>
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
        first->set_level_config_asset(config);
        ioj::settings::Settings settings;
        settings.turrets.detection_radius = 4321.f;
        settings.entity_definitions.turret.fire_point = {100.f, 200.f, 300.f};
        first->set_preview_settings(settings);
        invoke(*first, TEXT("apply_asset_configuration_to_all_instances"));
        for (auto* const proxy : {first, second}) {
            TestRunner->TestEqual(
                TEXT("Current turret detection radius applied"),
                proxy->FindComponentByClass<USphereComponent>()->GetUnscaledSphereRadius(),
                4321.f);
            TestRunner->TestTrue(
                TEXT("Current turret fire point applied"),
                proxy->FindComponentByClass<UArrowComponent>()->GetRelativeTransform().Equals(
                    FTransform{FVector{100., 200., 300.}}));
        }
    }
};
