#include "SpaceGamePresentation/presentation/LaserPresentation.h"

#include <ioj/column_math.h>
#include <ioj/sim/lasers/laser_source.h>
#include <SpaceGameRendering/SparkEffects.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/SceneComponent.h>
#include <ProfilingDebugging/CountersTrace.h>
#include <SandboxISMCComponent.h>

TRACE_DECLARE_INT_COUNTER(SandboxTestLaserISMCCount, TEXT("Sandbox/TestLaserISMCCount"));

namespace SpaceGame::LaserPresentation::Private {
auto make_seed(::ioj::sim::SimTick const tick, FVector3f const location, int32 const ordinal)
    -> uint32 {
    auto seed{HashCombineFast(GetTypeHash(static_cast<uint32>(tick.value())),
                              GetTypeHash(static_cast<uint32>(tick.value() >> 32)))};
    seed = HashCombineFast(seed, GetTypeHash(location));
    return HashCombineFast(seed, GetTypeHash(ordinal));
}
} // namespace SpaceGame::LaserPresentation::Private

namespace ioj {
FLaserPresentation::FLaserPresentation(USandboxISMCComponent& component,
                                       settings::LaserPresentation const& settings)
    : instances{&component}
    , settings_{settings} {
    auto const linear_colour{[](Vector3d rgb) {
        return FLinearColor{static_cast<float>(rgb.x()),
                            static_cast<float>(rgb.y()),
                            static_cast<float>(rgb.z()),
                            1.f};
    }};
    auto const& colours{settings.team_colours};
    team_colours_[Team::White] = linear_colour(colours.white);
    team_colours_[Team::Red] = linear_colour(colours.red);
    team_colours_[Team::Green] = linear_colour(colours.green);
    team_colours_[Team::Blue] = linear_colour(colours.blue);
    team_colours_[Team::Orange] = linear_colour(colours.orange);
    team_colours_[Team::Yellow] = linear_colour(colours.yellow);
}

void FLaserPresentation::clear_runtime_state_presentation() {
    instances->clear_instances();
}

void FLaserPresentation::begin_play_presentation(presentation::LaserView const& lasers,
                                                 int32 reserve) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FLaserPresentation::begin_play_presentation);
    TRACE_COUNTER_SET(SandboxTestLaserISMCCount, 0);

    if (!actor_config) {
        UE_LOG(LogSandboxLearning, Fatal, TEXT("actor_config is nullptr."));
    }
    if (!actor_config->mesh || !actor_config->material) {
        UE_LOG(LogSandboxLearning, Fatal, TEXT("actor_config is not ready."));
    }

    configure_ismc();
    instances->reserve_instances(reserve);

    update_ismc(lasers);
}

void FLaserPresentation::end_tick_presentation() {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FLaserPresentation::end_tick_presentation);
    TRACE_COUNTER_SET(SandboxTestLaserISMCCount, instances->get_instance_count());
}

void FLaserPresentation::configure_ismc() {
    instances->SetMobility(EComponentMobility::Movable);
    instances->SetRelativeScale3D(FVector{settings_.bolt_scale});
    instances->set_static_mesh(*actor_config->mesh);
    instances->SetMaterial(0, actor_config->material);

    instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    instances->SetGenerateOverlapEvents(false);
    instances->SetCanEverAffectNavigation(false);
    instances->SetCastShadow(false);
    instances->SetAffectDistanceFieldLighting(false);
    instances->SetReceivesDecals(false);
    instances->set_num_custom_data_floats(n_custom_ismc_floats);
}

void FLaserPresentation::update_ismc(presentation::LaserView const& lasers) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FLaserPresentation::update_ismc);
    instances->set_instances(
        settings_.bolt_scale > 0.f ? static_cast<int32>(lasers.locations.num()) : 0,
        ESandboxISMCParallelism::Auto,
        [this, &lasers](FSandboxISMCInstanceChunkWriter& chunk) { fill_chunk(lasers, chunk); });
}

void FLaserPresentation::fill_chunk(presentation::LaserView const& lasers,
                                    FSandboxISMCInstanceChunkWriter& chunk) const {
    auto const first_index{chunk.first_index()};
    auto const chunk_count{chunk.num()};
    auto const locations{lasers.locations};
    auto const rotations{lasers.rotations};
    auto const pitches{rotations.pitches};
    auto const yaws{rotations.yaws};
    auto const rolls{rotations.rolls};
    auto const sources{lasers.sources};
    auto const initial_lifetimes{lasers.initial_lifetimes};
    auto const spawn_times{lasers.spawn_times};
    // The packed instance format has unit scale. Undo the component's mesh scale on positions.
    auto const inverse_scale{1.f / settings_.bolt_scale};
    TArray<FVector3f, TInlineAllocator<1024>> transform_positions;
    transform_positions.SetNumUninitialized(chunk.num());
    TArray<FQuat4f, TInlineAllocator<1024>> transform_rotations;
    transform_rotations.SetNumUninitialized(chunk.num());
    for (int32 local_index{}; local_index < chunk_count; ++local_index) {
        auto const index{first_index + local_index};
        auto const location{
            FVector3f{locations.xs[index], locations.ys[index], locations.zs[index]}};
        auto const rotation{FRotator3f{pitches[index], yaws[index], rolls[index]}.Quaternion()};
        transform_positions[local_index] = location * inverse_scale;
        transform_rotations[local_index] = rotation;

        auto const colour{team_colours_[sources[index].team] * settings_.bolt_brightness};
        auto custom_data{chunk.custom_data(local_index)};
        custom_data[0] = colour.R;
        custom_data[1] = colour.G;
        custom_data[2] = colour.B;
        custom_data[3] = initial_lifetimes[index];
        custom_data[4] = spawn_times[index];
    }
    chunk.set_transforms<ESandboxISMCBoundsMode::Calculate>(transform_positions,
                                                            transform_rotations);
}

void FLaserPresentation::queue_hit_sparks(presentation::laser_hit_details::ConstView impacts,
                                          sim::SimTick tick,
                                          std::span<sim::FrameEventCounts const> ticks) {
    if (actor_config->impact_sparks.count <= 0) {
        return;
    }

    auto const& style{actor_config->impact_sparks};
    auto const locations{impacts.locations};
    auto const sources{impacts.sources};
    auto const directions{impacts.emission_directions};

    std::uint32_t first{};
    for (auto const counts : ticks) {
        for (auto index{first}; index < counts.impacts; ++index) {
            auto const location{to_unreal(locations[index])};
            auto const colour{team_colours_[sources[index].team]};
            spark_effects_->queue_burst({
                .emission =
                    {
                        .location = Vector3f{location},
                        .direction = directions[index],
                        .colour = {colour.R, colour.G, colour.B},
                        .seed = SpaceGame::LaserPresentation::Private::make_seed(
                            tick, location, static_cast<int32>(index - first)),
                    },
                .style = style.to_native(),
            });
        }
        first = counts.impacts;
        tick.set_value(tick.value() + 1);
    }
}

} // namespace ioj
