#include "SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h"

#include "Engine/World.h"

float UEnergyBombRendererComponent::glare_for_view(FVector const& camera_location,
                                                   FVector const& camera_forward) const {
    constexpr float max_glare{0.08f};
    constexpr float rise_time{0.03f};
    constexpr float end_time{0.4f};
    auto const now{GetWorld()->GetTimeSeconds()};
    float total{};
    for (auto const& batch : batches_) {
        auto const strength{batch.settings.glare_strength};
        if (strength <= 0.f) {
            continue;
        }
        auto const angle{FMath::Lerp(4.f, 8.f, FMath::SmoothStep(0.2f, 1.f, strength))};
        auto const cone_edge{FMath::Cos(FMath::DegreesToRadians(angle))};
        auto const range{4.0 * batch.settings.radius};
        for (int32 i{batch.instances.Num() - 1}; i >= 0; --i) {
            auto const& instance{batch.instances[i]};
            auto const age{static_cast<float>(now - instance.W)};
            if (age >= end_time) {
                break;
            }
            auto const offset{FVector{FVector3f{instance}} - camera_location};
            auto const alignment{static_cast<float>(offset.GetSafeNormal().Dot(camera_forward))};
            if (alignment <= cone_edge) {
                continue;
            }

            auto const angular_weight{FMath::SmoothStep(cone_edge, 1.f, alignment)};
            auto const distance_weight{1.0 / (1.0 + offset.SizeSquared() / (range * range))};
            auto const pulse{FMath::SmoothStep(0.f, rise_time, age) *
                             (1.f - FMath::SmoothStep(rise_time, end_time, age))};
            total +=
                max_glare * strength * angular_weight * static_cast<float>(distance_weight) * pulse;
        }
    }

    return FMath::Min(total, max_glare);
}
