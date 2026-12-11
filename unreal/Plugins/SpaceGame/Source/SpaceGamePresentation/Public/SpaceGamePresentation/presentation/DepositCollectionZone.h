#pragma once

#include <Components/LineBatchComponent.h>
#include <SceneManagement.h>

namespace ioj {
inline void append_deposit_collection_zone(TArray<FBatchedLine>& lines,
                                           FVector const& centre,
                                           double radius,
                                           float lifetime,
                                           uint32 batch_id = ULineBatchComponent::INVALID_ID) {
    FLinearColor const colour{1.f, 0.65f, 0.12f};
    constexpr int32 segments{64};
    auto xy{centre + FVector{radius, 0., 0.}};
    auto xz{xy};
    for (int32 i{1}; i <= segments; ++i) {
        double sine{};
        double cosine{};
        FMath::SinCos(&sine, &cosine, UE_DOUBLE_TWO_PI * i / segments);
        auto const next_xy{centre + FVector{radius * cosine, radius * sine, 0.}};
        auto const next_xz{centre + FVector{radius * cosine, 0., radius * sine}};
        lines.Emplace(xy, next_xy, colour, lifetime, 0.f, SDPG_World, batch_id);
        lines.Emplace(xz, next_xz, colour, lifetime, 0.f, SDPG_World, batch_id);
        xy = next_xy;
        xz = next_xz;
    }
}
}
