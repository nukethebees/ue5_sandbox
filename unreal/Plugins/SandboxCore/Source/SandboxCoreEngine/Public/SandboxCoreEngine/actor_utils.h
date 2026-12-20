#pragma once

#include <SandboxCore/log_categories.h>

#include <Engine/World.h>
#include <EngineUtils.h>
#include <GameFramework/Actor.h>
#include <UObject/Object.h>

namespace ioj {
template <typename T>
auto get_first_actor(UWorld& world) -> T* {
    for (TActorIterator<T> it{&world}; it; ++it) {
        return *it;
    }

    return nullptr;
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
