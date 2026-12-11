#include "SandboxEditor/levels/S7LevelAuthoringActors.h"

#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"
#include "SandboxEditor/levels/S7LevelAuthoringSession.h"
#include "SandboxEditor/levels/S7SceneActors.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/levels/authoring/identifiers.h>
#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/infrastructure/WorldEntityProxies.h>
#include <SpaceGame/ships/capital/TestCapitalShipProxy.h>
#include <SpaceGame/ships/fighter/TestFighterProxy.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/entities/TeamColours.h>

#include <SandboxCoreEngine/strings.h>

#include <CoreGlobals.h>
#include <Engine/Level.h>
#include <UObject/UnrealType.h>

#include <algorithm>
#include <type_traits>
#include <utility>

namespace ioj::editor {

namespace {
auto proxy_kind(levels::EntityArchetype archetype, auto const& proxy) -> FString {
    auto kind{to_fstring(levels::to_string(archetype))};
    if constexpr (std::is_same_v<std::remove_cvref_t<decltype(proxy)>, ATestStaticTurretsProxy>) {
        kind = proxy.weapon == ETurretWeapon::Beam ? TEXT("turret-beam") : TEXT("turret-laser");
    } else if constexpr (std::is_same_v<std::remove_cvref_t<decltype(proxy)>, APowerProxyBase>) {
        if (proxy.IsA(APowerGeneratorProxy::StaticClass())) {
            kind = TEXT("power-generator");
        } else if (proxy.IsA(APowerRelayProxy::StaticClass())) {
            kind = TEXT("power-relay");
        }
    }

    return kind;
}

auto proxy_label_prefix(levels::EntityArchetype archetype, auto const& proxy) -> FString {
    auto const kind{proxy_kind(archetype, proxy)};
    if (levels::is_unowned(archetype)) {
        return (kind + TEXT("-")).ToLower();
    }

    auto const team_name{
        StaticEnum<ETestTeam>()->GetNameStringByValue(static_cast<int64>(proxy.get_team()))};
    return (kind + TEXT("-") + team_name + TEXT("-")).ToLower();
}

bool has_indexed_label(FString const& label, FString const& prefix) {
    if (!label.StartsWith(prefix, ESearchCase::CaseSensitive)) {
        return false;
    }

    auto const suffix{label.Mid(prefix.Len())};
    return !suffix.IsEmpty() && FChar::IsDigit(suffix[0]) &&
           suffix == FString::FromInt(FCString::Atoi(*suffix));
}

void assign_proxy_labels(ULevel const& level, TSet<AActor*> const* selected) {
    SceneActors const scene{level};
    TMap<FString, AActor*> bound_ids;
    auto const document{find_level_authoring_document(level)};
    if (document && *document) {
        for (auto const& binding : (*document)->entities) {
            if (IsValid(binding.actor)) {
                bound_ids.Add(binding.id, binding.actor.Get());
            }
        }
    }

    TSet<FString> occupied;
    struct Candidate {
        AActor* actor;
        FString prefix;
    };
    TArray<Candidate> pending;
    scene.for_each_scene_actor([&](auto& actor, levels::EntityArchetype archetype) {
        if (selected && selected->Contains(&actor) && !GIsTransacting) {
            FString root{TEXT("Unowned")};
            if (!levels::is_unowned(archetype)) {
                auto team{ETestTeam::White};
                if constexpr (requires { actor.get_team(); }) {
                    team = actor.get_team();
                }
                root = StaticEnum<ETestTeam>()->GetNameStringByValue(static_cast<int64>(team));
            }
            actor.SetFolderPath(FName{root / proxy_kind(archetype, actor)});
        }

        if constexpr (requires { actor.custom_name; }) {
            if (!selected || selected->Contains(&actor)) {
                if (actor.custom_name.IsNone()) {
                    pending.Add(Candidate{&actor, proxy_label_prefix(archetype, actor)});
                    return;
                }
                actor.SetActorLabel(actor.custom_name.ToString());
            }
        }
        occupied.Add(canonical_s7_level_entity_id(actor.GetActorLabel(), TEXTVIEW("entity")));
    });

    auto const available{[&](FString const& label, AActor* actor) {
        auto const* owner{bound_ids.Find(label)};
        return !occupied.Contains(label) && (!owner || *owner == actor);
    }};
    for (auto& candidate : pending) {
        auto const& current{candidate.actor->GetActorLabel()};
        if (has_indexed_label(current, candidate.prefix) && available(current, candidate.actor)) {
            occupied.Add(current);
            candidate.actor = nullptr;
        }
    }

    TMap<FString, int32> next_indices;
    for (auto const& candidate : pending) {
        if (!candidate.actor) {
            continue;
        }
        auto& index{next_indices.FindOrAdd(candidate.prefix)};
        FString label;
        do {
            label = candidate.prefix + FString::FromInt(index++);
        } while (!available(label, candidate.actor));

        candidate.actor->SetActorLabel(label);
        occupied.Add(label);
    }
}
}

void name_placed_s7_proxies(ULevel const& level, TSet<AActor*> const& placed) {
    assign_proxy_labels(level, &placed);
}
void set_s7_proxy_team(AActor& actor, ETestTeam team) {
    SceneActors::visit_scene_actor(actor, [&](auto& proxy, auto) {
        if (proxy.get_team() == team) {
            return;
        }
        auto* const property{FindFProperty<FProperty>(proxy.GetClass(), TEXT("team"))};
        check(property);
        proxy.Modify();
        proxy.PreEditChange(property);
        proxy.set_team(team);
        FPropertyChangedEvent event{property, EPropertyChangeType::ValueSet};
        proxy.PostEditChangeProperty(event);
    });
}
void refresh_s7_proxy_labels(ULevel const& level) {
    assign_proxy_labels(level, nullptr);
}

void apply_s7_proxy_settings(AActor& actor, AS7LevelAuthoringDocument const& document) {
    SceneActors::visit_scene_actor(actor, [&](auto& proxy, auto) {
        if constexpr (requires { proxy.set_level_config_asset(document.level_config.Get()); }) {
            proxy.set_level_config_asset(document.level_config.Get());
        }
        if constexpr (requires { proxy.set_preview_settings(document.preview_settings); }) {
            proxy.set_preview_settings(document.preview_settings);
        }
        if constexpr (requires { proxy.set_preview_palette(document.preview_team_colours); }) {
            proxy.set_preview_palette(document.preview_team_colours);
        }
    });
}

void set_s7_proxy_settings(ULevel const& level,
                           AS7LevelAuthoringDocument& document,
                           settings::Settings const& settings) {
    document.preview_settings = settings;
    document.preview_team_colours = make_team_colours(settings.presentation.team_colours);
    for (auto const actor : level.Actors) {
        if (IsValid(actor)) {
            apply_s7_proxy_settings(*actor, document);
        }
    }
}

void refresh_s7_proxy_settings(ULevel const& level, AS7LevelAuthoringDocument& document) {
    if (document.source_path.IsEmpty()) {
        set_s7_proxy_settings(level, document, {});
        return;
    }

    auto settings{read_s7_authored_settings(document)};
    if (!settings) {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("Cannot load proxy settings: %s"),
               *settings.error());
        return;
    }

    set_s7_proxy_settings(level, document, *settings);
}

auto s7_actor_script_id(AActor const& actor, FString const* bound_id) -> FString {
    FString name{actor.GetActorLabel()};
    SceneActors::visit_scene_actor(actor, [&](auto const& proxy, auto) {
        if (!proxy.export_to_script && bound_id) {
            name = *bound_id;
        } else if constexpr (requires { proxy.custom_name; }) {
            if (!proxy.custom_name.IsNone()) {
                name = proxy.custom_name.ToString();
            }
        }
    });
    return canonical_s7_level_entity_id(name, TEXTVIEW("entity"));
}

auto s7_actor_label_for_id(FString const& id) -> FString {
    // Unreal reserves None. The quoted Scheme symbol round-trips to the same ID.
    return id == TEXT("none") ? FString{TEXT("'none")} : id;
}

void restore_s7_proxy_identity(AActor& actor,
                               FString const& id,
                               AActor const* previous,
                               FString const& team_folder) {
    auto label{s7_actor_label_for_id(id)};
    SceneActors::visit_scene_actor(actor, [&](auto& proxy, auto archetype) {
        actor.SetFolderPath(FName{team_folder / proxy_kind(archetype, proxy)});
        if constexpr (requires { proxy.custom_name; }) {
            using Proxy = std::remove_cvref_t<decltype(proxy)>;
            auto const* prior{Cast<Proxy>(previous)};
            if (prior && !prior->custom_name.IsNone() &&
                canonical_s7_level_entity_id(prior->custom_name.ToString(), TEXTVIEW("entity")) ==
                    id) {
                proxy.custom_name = prior->custom_name;
                label = prior->custom_name.ToString();
            } else if (!has_indexed_label(id, proxy_label_prefix(archetype, proxy))) {
                proxy.custom_name = FName{*label};
            }
        }
    });
    actor.SetActorLabel(label);
}

auto resolve_s7_level_actor(AActor const& actor) -> TOptional<FS7LevelResolvedActor> {
    TOptional<FS7LevelResolvedActor> result;
    SceneActors::visit_scene_actor(actor, [&](auto const& proxy, auto archetype) {
        using Actor = std::remove_cvref_t<decltype(proxy)>;
        auto const native_team{to_native(proxy.get_team())};
        if (!std::ranges::contains(EnumTraits<Team>::values, native_team)) {
            return;
        }
        double spawn_time{};
        if constexpr (!std::is_same_v<Actor, ATestSpaceShip>) {
            spawn_time = proxy.spawn_time_seconds;
        }
        result.Emplace(
            FS7LevelResolvedActor{archetype, native_team, spawn_time, proxy.export_to_script});
    });
    return result;
}

auto s7_level_actor_class(levels::EntitySpawnDefinition const& entity,
                          USpaceGameLevelConfig const& config) -> UClass* {
    UClass* type{};
    SceneActors::visit_archetype(entity.archetype, [&]<typename Actor>() {
        if constexpr (std::is_same_v<Actor, ATestSpaceShip>) {
            type = config.classes.player_ship_class.Get();
        } else if constexpr (std::is_same_v<Actor, ATestCapitalShipProxy>) {
            type = config.classes.capital_ship_proxy_class.Get();
        } else if constexpr (std::is_same_v<Actor, ATestStaticTurretsProxy>) {
            type = config.classes.static_turret_proxy_class.Get();
        } else if constexpr (std::is_same_v<Actor, APowerProxyBase>) {
            type = entity.power_node_mode == sim::PowerNodeMode::Relay
                     ? APowerRelayProxy::StaticClass()
                     : APowerGeneratorProxy::StaticClass();
        } else {
            type = Actor::StaticClass();
        }
    });
    return type;
}

auto canonical_s7_level_entity_id(FStringView const text, FStringView const fallback) -> FString {
    if (is_canonical_s7_level_entity_id(text)) {
        return FString{text};
    }
    return to_fstring(levels::authoring::canonical_symbol(TCHAR_TO_UTF8(*FString{text}),
                                                          TCHAR_TO_UTF8(*FString{fallback})));
}

auto is_canonical_s7_level_entity_id(FStringView const value) -> bool {
    return levels::authoring::is_canonical_symbol(TCHAR_TO_UTF8(*FString{value}));
}

}
