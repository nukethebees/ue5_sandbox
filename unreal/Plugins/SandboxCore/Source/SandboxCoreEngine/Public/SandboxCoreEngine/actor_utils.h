#pragma once

#include <SandboxCore/log_categories.h>

#include <Containers/ArrayView.h>
#include <Engine/World.h>
#include <EngineUtils.h>
#include <GameFramework/Actor.h>
#include <Templates/SubclassOf.h>
#include <UObject/Object.h>

namespace ioj {
template <typename T>
auto get_first_actor(UWorld& world) -> T* {
    for (TActorIterator<T> it{&world}; it; ++it) {
        return *it;
    }

    return nullptr;
}

inline auto actor_is_any(AActor const& actor,
                         TConstArrayView<TSubclassOf<AActor>> const actor_classes) -> bool {
    for (auto const actor_class : actor_classes) {
        if (actor.IsA(actor_class)) {
            return true;
        }
    }
    return false;
}

template <typename TActor, typename F>
void for_each_instance(TActor& actor, F&& fn) {
    auto* world{actor.GetWorld()};
    if (!world) {
        UE_LOG(LogSandboxCore, Warning, TEXT("for_each_instance: world is nullptr."));
        return;
    }

    for (auto it{TActorIterator<TActor>{world}}; it; ++it) {
        auto* instance{*it};
        if (!IsValid(instance)) {
            continue;
        }

        fn(*instance);
    }
}
}
