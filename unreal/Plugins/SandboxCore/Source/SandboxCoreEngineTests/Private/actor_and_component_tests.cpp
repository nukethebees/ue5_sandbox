#include <SandboxCoreEngine/actor_components.h>
#include <SandboxCoreEngine/actor_utils.h>

#include <Components/SceneComponent.h>
#include <Containers/Array.h>
#include <CQTest.h>
#include <Engine/TriggerBox.h>
#include <Engine/World.h>
#include <GameFramework/Actor.h>
#include <UObject/UObjectGlobals.h>

TEST_CLASS(ActorsAndComponents, "SandboxCoreEngine.LevelTests")
{
    BEFORE_EACH()
    { world_ = UWorld::CreateWorld(EWorldType::Editor, false); }

    AFTER_EACH()
    { world_->DestroyWorld(false); }

    TEST_METHOD(ActorQueriesTrackSpawnedAndDestroyedActors)
    {
        TestRunner->TestNull(TEXT("The empty world has no trigger boxes"),
                             ioj::get_first_actor<ATriggerBox>(*world_));

        auto* const first{world_->SpawnActor<ATriggerBox>()};
        auto* const second{world_->SpawnActor<ATriggerBox>()};
        if (!TestRunner->TestNotNull(TEXT("The first trigger box spawns"), first) ||
            !TestRunner->TestNotNull(TEXT("The second trigger box spawns"), second)) {
            return;
        }

        auto* const found{ioj::get_first_actor<ATriggerBox>(*world_)};
        if (!TestRunner->TestTrue(TEXT("Lookup finds a spawned actor"),
                                  found == first || found == second)) {
            return;
        }

        TArray<ATriggerBox*> visited;
        ioj::for_each_instance(*first, [&visited](ATriggerBox& actor) { visited.Add(&actor); });
        TestRunner->TestEqual(TEXT("Both trigger boxes are visited"), visited.Num(), 2);
        TestRunner->TestTrue(TEXT("Visits the first trigger box"), visited.Contains(first));
        TestRunner->TestTrue(TEXT("Visits the second trigger box"), visited.Contains(second));

        found->Destroy();
        auto* const surviving{found == first ? second : first};
        TestRunner->TestTrue(TEXT("Lookup returns the surviving trigger box"),
                             ioj::get_first_actor<ATriggerBox>(*world_) == surviving);
    }

    TEST_METHOD(CreateAttachedComponentConfiguresOwnershipAndRegistration)
    {
        auto* const actor{world_->SpawnActor<AActor>()};
        auto* const root{NewObject<USceneComponent>(actor, TEXT("Root"))};
        actor->SetRootComponent(root);
        actor->AddInstanceComponent(root);
        root->RegisterComponent();

        auto* const child{ioj::create_attached_instance_component<USceneComponent>(
            *actor, TEXT("GeneratedChild"), *root)};

        TestRunner->TestNotNull(TEXT("Component is created"), child);
        TestRunner->TestTrue(TEXT("Component has the requested name"),
                             child->GetFName() == TEXT("GeneratedChild"));
        TestRunner->TestTrue(TEXT("Actor owns the component"), child->GetOwner() == actor);
        TestRunner->TestTrue(TEXT("Component is registered"), child->IsRegistered());
        TestRunner->TestTrue(TEXT("Component is attached to the parent"),
                             child->GetAttachParent() == root);
        TestRunner->TestTrue(TEXT("Component is an instance component"),
                             actor->GetInstanceComponents().Contains(child));
    }

    TEST_METHOD(DestroyHelpersRemoveOnlyRequestedComponents)
    {
        auto* const actor{world_->SpawnActor<AActor>()};
        auto* const root{NewObject<USceneComponent>(actor, TEXT("Root"))};
        actor->SetRootComponent(root);
        actor->AddInstanceComponent(root);
        root->RegisterComponent();

        TArray<USceneComponent*> components{
            ioj::create_attached_instance_component<USceneComponent>(*actor, TEXT("First"), *root),
            ioj::create_attached_instance_component<USceneComponent>(*actor, TEXT("Second"), *root),
            ioj::create_attached_instance_component<USceneComponent>(*actor, TEXT("Third"), *root),
        };
        auto* const first{components[0]};
        auto* const second{components[1]};
        auto* const third{components[2]};
        third->DestroyComponent();
        components[2] = nullptr;

        ioj::destroy_components_at_array_end(components, 2);

        TestRunner->TestEqual(TEXT("Only the leading component remains"), components.Num(), 1);
        TestRunner->TestTrue(TEXT("Leading component remains registered"), first->IsRegistered());
        TestRunner->TestFalse(TEXT("Second component is unregistered"), second->IsRegistered());
        TestRunner->TestFalse(TEXT("Third component is unregistered"), third->IsRegistered());

        components.Add(nullptr);
        ioj::destroy_components_array(components);
        TestRunner->TestTrue(TEXT("All component entries are removed"), components.IsEmpty());
        TestRunner->TestFalse(TEXT("Leading component is destroyed"), first->IsRegistered());
    }

  private:
    UWorld* world_{};
};
