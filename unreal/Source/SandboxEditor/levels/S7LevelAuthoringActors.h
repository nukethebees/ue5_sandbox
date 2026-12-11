#pragma once
#include <ioj/levels/entity_archetype.h>
#include <ioj/settings/settings.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>

#include <CoreMinimal.h>

class AActor;
class AS7LevelAuthoringDocument;
class ULevel;

namespace ioj {
class USpaceGameLevelConfig;
}

namespace ioj::levels {
struct EntitySpawnDefinition;
}

namespace ioj::editor {
struct FS7LevelResolvedActor {
    levels::EntityArchetype archetype{};
    Team team{};
    double spawn_time_seconds{};
    bool export_to_script{};
};

void name_placed_s7_proxies(ULevel const& level, TSet<AActor*> const& placed);
void set_s7_proxy_team(AActor& actor, ETestTeam team);
void apply_s7_proxy_settings(AActor& actor, AS7LevelAuthoringDocument const& document);
void set_s7_proxy_settings(ULevel const& level,
                           AS7LevelAuthoringDocument& document,
                           settings::Settings const& settings);
void refresh_s7_proxy_settings(ULevel const& level, AS7LevelAuthoringDocument& document);
void refresh_s7_proxy_labels(ULevel const& level);
auto s7_actor_script_id(AActor const& actor, FString const* bound_id) -> FString;
auto s7_actor_label_for_id(FString const& id) -> FString;
void restore_s7_proxy_identity(AActor& actor,
                               FString const& id,
                               AActor const* previous,
                               FString const& team_folder);
auto resolve_s7_level_actor(AActor const& actor) -> TOptional<FS7LevelResolvedActor>;
auto s7_level_actor_class(levels::EntitySpawnDefinition const& entity,
                          USpaceGameLevelConfig const& config) -> UClass*;
auto canonical_s7_level_entity_id(FStringView text, FStringView fallback) -> FString;
auto is_canonical_s7_level_entity_id(FStringView id) -> bool;
}
