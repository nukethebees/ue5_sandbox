#include <SpaceGamePresentation/presentation/LevelPresentation.h>
#include <SpaceGamePresentation/simulation/CollisionGridVisualizationComponent.h>
#include <SpaceGameRendering/SparkRendererComponent.h>

#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <SandboxISMCComponent.h>

namespace ioj {
auto FLevelPresentationComponents::is_valid() const -> bool {
    return IsValid(lasers) && IsValid(capital_ships) && IsValid(fighters) && IsValid(turrets) &&
           IsValid(sparks) && IsValid(explosions) && IsValid(soft_targets) &&
           IsValid(collision_grid) && IsValid(mines) && IsValid(missiles);
}
}
