#include "SpaceGame/simulation/SpaceGameLevelConfig.h"

#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>

#include <SandboxCoreEngine/VectorConversion.h>

#if WITH_EDITOR
#include <Misc/DataValidation.h>
#endif

namespace ioj {
auto s7_level_config::load_canonical() -> USpaceGameLevelConfig* {
    static TSoftObjectPtr<USpaceGameLevelConfig> const asset{
        FSoftObjectPath{canonical_object_path}};
    return asset.LoadSynchronous();
}

FScenarioClassConfig::FScenarioClassConfig()
    : static_turret_proxy_class{ATestStaticTurretsProxy::StaticClass()} {}

auto USpaceGameLevelConfig::is_valid(bool const require_presentation) const noexcept -> bool {
    TArray<FString> errors;
    get_validation_errors(errors, require_presentation);
    return errors.IsEmpty();
}

void
    USpaceGameLevelConfig::get_validation_errors(TArray<FString>& errors,
                                                 bool const require_presentation,
                                                 settings::Presentation const& presentation) const {
#define REQUIRE_CONFIG(condition, message) \
    if (!(condition)) {                    \
        errors.Emplace(TEXT(message));     \
    }

    if (require_presentation) {
        REQUIRE_CONFIG(capital_ships.mesh, "capital_ships.mesh is null");
        REQUIRE_CONFIG(fighters.mesh, "fighters.mesh is null");
        REQUIRE_CONFIG(turrets.mesh, "turrets.mesh is null");
        REQUIRE_CONFIG(laser_projectiles.mesh, "laser_projectiles.mesh is null");
        REQUIRE_CONFIG(laser_projectiles.material, "laser_projectiles.material is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.mesh, "entity_overlay.soft_target.mesh is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.material,
                       "entity_overlay.soft_target.material is null");
    }
    REQUIRE_CONFIG(presentation.laser_projectiles.max_cull_distance >=
                       presentation.laser_projectiles.min_cull_distance,
                   "laser_projectiles cull distance range is invalid");

#undef REQUIRE_CONFIG
}

#if WITH_EDITOR
EDataValidationResult USpaceGameLevelConfig::IsDataValid(FDataValidationContext& context) const {
    auto result{Super::IsDataValid(context)};

    TArray<FString> errors;
    get_validation_errors(errors);
    for (auto const& error : errors) {
        context.AddError(FText::FromString(error));
    }

    if (!errors.IsEmpty()) {
        return EDataValidationResult::Invalid;
    }
    return result == EDataValidationResult::NotValidated ? EDataValidationResult::Valid : result;
}
#endif

} // namespace ioj
