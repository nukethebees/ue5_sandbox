#include "SpaceGameRendering/SparkRendererComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ProfilingDebugging/CountersTrace.h"
#include "UObject/UObjectIterator.h"

TRACE_DECLARE_INT_COUNTER(SandboxSparkRequested, TEXT("Sandbox/Sparks/Requested"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkAdmitted, TEXT("Sandbox/Sparks/Admitted"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkOverwritten, TEXT("Sandbox/Sparks/Overwritten"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkDroppedBursts, TEXT("Sandbox/Sparks/DroppedBursts"));
TRACE_DECLARE_FLOAT_COUNTER(SandboxSparkSubmissionMs, TEXT("Sandbox/Sparks/SubmissionMs"));

namespace ioj {
auto USparkRendererComponent::submit_bursts(std::span<presentation::SparkBurst const> bursts,
                                            float const effect_time,
                                            int64 const dropped_bursts)
    -> presentation::SparkSubmissionResult {
    check(IsInGameThread());
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::USparkRendererComponent::submit_bursts);
    auto const transform{GetComponentTransform()};
    if (!bursts.empty() && !transform.Equals(FTransform::Identity, 0.0)) {
        local_bursts_.Reset();
        local_bursts_.Append(bursts.data(), static_cast<int32>(bursts.size()));
        for (auto& burst : local_bursts_) {
            auto& emission{burst.emission};
            emission.location = Vector3f{transform.InverseTransformPosition(
                FVector{emission.location.x(), emission.location.y(), emission.location.z()})};
            emission.direction = Vector3f{transform.InverseTransformVectorNoScale(
                FVector{emission.direction.x(), emission.direction.y(), emission.direction.z()})};
        }
        bursts = {local_bursts_.GetData(), static_cast<std::size_t>(local_bursts_.Num())};
    }

    auto const submission_start_cycles{FPlatformTime::Cycles64()};
    effect_time_ = effect_time;
    auto const before{pending_gpu_batches_.upload_bytes()};
    auto const result{storage_.append_bursts(bursts, effect_time, pending_gpu_batches_)};
    last_submission_upload_bytes_ =
        static_cast<int32>(pending_gpu_batches_.upload_bytes() - before);
    MarkRenderDynamicDataDirty();
    auto const submission_milliseconds{
        FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - submission_start_cycles)};
    TRACE_COUNTER_SET(SandboxSparkRequested, result.requested);
    TRACE_COUNTER_SET(SandboxSparkAdmitted, result.admitted);
    TRACE_COUNTER_SET(SandboxSparkOverwritten, result.replaced_slots);
    TRACE_COUNTER_SET(SandboxSparkDroppedBursts, dropped_bursts);
    TRACE_COUNTER_SET(SandboxSparkSubmissionMs, submission_milliseconds);
    return result;
}
}

namespace SpaceGame::Sparks::Private {
void emit_debug_burst(TArray<FString> const& arguments, UWorld* const world) {
    if (!IsValid(world)) {
        return;
    }
    for (TObjectIterator<ioj::USparkRendererComponent> iterator; iterator; ++iterator) {
        auto& renderer{**iterator};
        if (renderer.GetWorld() != world || !renderer.IsRegistered()) {
            continue;
        }
        auto const location{FVector3f{
            world->GetFirstPlayerController()
                ? world->GetFirstPlayerController()->PlayerCameraManager->GetCameraLocation() +
                      world->GetFirstPlayerController()
                              ->PlayerCameraManager->GetActorForwardVector() *
                          1000.0f
                : FVector::ZeroVector}};
        auto const capacity{renderer.get_capacity()};
        auto const particles_per_burst{
            arguments.IsValidIndex(0) ? FMath::Clamp(FCString::Atoi(*arguments[0]), 1, capacity)
                                      : 256};
        auto const burst_count{arguments.IsValidIndex(1)
                                   ? FMath::Clamp(FCString::Atoi(*arguments[1]), 1, capacity)
                                   : 1};
        auto const lifetime{arguments.IsValidIndex(2)
                                ? FMath::Max(FCString::Atof(*arguments[2]), UE_SMALL_NUMBER)
                                : 0.8f};
        if (!FMath::IsFinite(lifetime)) {
            UE_LOG(LogConsoleResponse, Warning, TEXT("Spark lifetime must be finite."));
            return;
        }

        TArray<ioj::presentation::SparkBurst> bursts;
        bursts.Reserve(burst_count);
        for (int32 burst_index{0}; burst_index < burst_count; ++burst_index) {
            bursts.Add({
                .emission = {.location = ioj::Vector3f{location},
                             .direction = {0.f, 0.f, 1.f},
                             .colour = {1.f, 0.35f, 0.05f},
                             .seed = 0x51a7c0deu + static_cast<uint32>(burst_index)},
                .style = {.count = particles_per_burst,
                          .speed = {2000.0f, 8000.0f},
                          .lifetime = {lifetime, lifetime},
                          .size = {5.0f, 15.0f},
                          .intensity = 30.0f,
                          .spread_angle_degrees = 180.0f,
                          .streak_time = 0.03f},
            });
        }
        renderer.submit_bursts({bursts.GetData(), static_cast<std::size_t>(bursts.Num())},
                               renderer.get_effect_time());
        return;
    }
}

FAutoConsoleCommandWithWorldAndArgs debug_burst_command{
    TEXT("sg.Sparks.DebugBurst"),
    TEXT("Emits fixed-seed sparks in front of the player camera. Arguments: "
         "[particles_per_burst=256] [burst_count=1] [lifetime=0.8]."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&emit_debug_burst)};
} // namespace SpaceGame::Sparks::Private
