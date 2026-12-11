#include "SandboxEditor/levels/S7PowerConnectionPreview.h"

#include "SandboxEditor/levels/S7SceneActors.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/DepositCollectionZone.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <Algo/Compare.h>
#include <Components/LineBatchComponent.h>
#include <Editor.h>
#include <Engine/Level.h>
#include <Engine/World.h>
#include <EngineUtils.h>
#include <SceneManagement.h>

#include <filesystem>
#include <type_traits>

namespace ioj::editor {
namespace power_preview {
struct Node {
    Team team;
    FVector input;
    FVector output;
    double range_squared;
    int32 hops;

    bool reaches(Team target_team, FVector const& target) const {
        return team == target_team && FVector::DistSquared(output, target) <= range_squared;
    }
};

struct Receiver {
    Team team;
    FVector input;
};

static FDelegateHandle tick_handle;
static TOptional<bool> enabled;
static TWeakObjectPtr<ULineBatchComponent> previous_batcher;
static TArray<FBatchedLine> previous_lines;
inline constexpr uint32 batch_id{0x53375057}; // S7PW

void read_switch() {
    std::filesystem::path const root{*level_scripts_directory()};
    auto const value{levels::authoring::DefinitionReader{root}.read_script_file(
        root / "Settings/editor-previews.scm", "show-power-connections")};
    if (!value) {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("%s"),
               *to_fstring(levels::format_diagnostics(value.error())));
    } else if (value->node(value->root).kind == s7::NodeKind::Boolean) {
        enabled = value->boolean(value->root);
        return;
    } else {
        UE_LOG(LogS7LevelAuthoring,
               Warning,
               TEXT("editor-previews.scm: show-power-connections must be #t or #f."));
    }
    enabled = false;
}

auto lines_for_world(UWorld& world) -> TArray<FBatchedLine> {
    TArray<FBatchedLine> lines;
    auto const show_power{enabled.GetValue() && TActorIterator<APowerProxyBase>{&world}};
    TActorIterator<AResourceDepositProxy> deposits{&world};
    if (!show_power && !deposits) {
        return lines;
    }
    auto const* settings{scheme_preview_settings(&world)};
    if (!settings) {
        return lines;
    }

    auto const& geometry{settings->entity_geometry};
    if (deposits && settings->presentation.debug.show_deposit_collection_zones()) {
        auto const radius{
            sim::deposit_collection_radius(settings->economy.deposit_collection_radius, geometry)};
        for (; deposits; ++deposits) {
            if (deposits->GetLevel()->bIsVisible && !deposits->IsHiddenEd()) {
                append_deposit_collection_zone(
                    lines, deposits->GetActorLocation(), radius, -1.f, batch_id);
            }
        }
    }
    if (!show_power) {
        return lines;
    }

    TArray<Node> nodes;
    TArray<int32> powered;
    TArray<Receiver> receivers;
    for (auto* level : world.GetLevels()) {
        if (!level->bIsVisible) {
            continue;
        }
        SceneActors{*level}.for_each_scene_actor([&]<typename Actor>(Actor& actor, auto) {
            auto const socket_position{[&](auto const& socket) {
                return actor.GetActorTransform().TransformPositionNoScale(
                    to_unreal(socket.location));
            }};
            if constexpr (std::is_same_v<Actor, APowerProxyBase>) {
                auto const generator{actor.node_mode() == EPowerNodeMode::Generator};
                auto const mode{generator ? sim::PowerNodeMode::Generator
                                          : sim::PowerNodeMode::Relay};
                auto const input{socket_position(generator ? geometry.generator_power_in_socket
                                                           : geometry.relay_power_in_socket)};
                auto const output{socket_position(generator ? geometry.generator_power_out_socket
                                                            : geometry.relay_power_out_socket)};
                auto const index{
                    nodes.Add({to_native(actor.get_team()),
                               input,
                               output,
                               FMath::Square(double(settings->economy.connection_range(mode))),
                               generator ? 0 : INDEX_NONE})};
                if (generator) {
                    powered.Add(index);
                }
            } else if constexpr (std::is_same_v<Actor, ATestStaticTurretsProxy>) {
                receivers.Add(
                    {to_native(actor.get_team()), socket_position(geometry.turret_power_socket)});
            } else if constexpr (std::is_same_v<Actor, AMissilePlatformProxy>) {
                receivers.Add({to_native(actor.get_team()),
                               socket_position(geometry.missile_platform_power_socket)});
            } else if constexpr (std::is_same_v<Actor, APointsFactoryProxy>) {
                receivers.Add({to_native(actor.get_team()),
                               socket_position(geometry.points_factory_power_socket)});
            } else if constexpr (std::is_same_v<Actor, AResourceBuildingProxy>) {
                receivers.Add({to_native(actor.get_team()),
                               socket_position(geometry.resource_building_power_socket)});
            }
        });
    }

    for (int32 next{}; next < powered.Num(); ++next) {
        auto const& source{nodes[powered[next]]};
        for (int32 i{}; i < nodes.Num(); ++i) {
            auto& target{nodes[i]};
            if (target.hops == INDEX_NONE && source.reaches(target.team, target.input)) {
                target.hops = source.hops + 1;
                powered.Add(i);
            }
        }
    }

    auto const colours{make_team_colour_cache(settings->presentation.team_colours)};
    auto const connect{[&](Node const& source, FVector const& input, float opacity) {
        lines.Emplace(source.output,
                      input,
                      colours[source.team].CopyWithNewOpacity(opacity),
                      -1.f,
                      0.f,
                      SDPG_World,
                      batch_id);
    }};
    for (int32 i{}; i < nodes.Num(); ++i) {
        auto const& a{nodes[i]};
        if (a.hops == INDEX_NONE) {
            continue;
        }
        for (int32 j{}; j < i; ++j) {
            auto const& b{nodes[j]};
            if (b.hops == INDEX_NONE) {
                continue;
            }
            auto const sends{a.reaches(b.team, b.input)};
            if (b.reaches(a.team, a.input) && (!sends || b.hops <= a.hops)) {
                connect(b, a.input, 1.f);
            } else if (sends) {
                connect(a, b.input, 1.f);
            }
        }
    }
    for (auto const& receiver : receivers) {
        Node const* nearest{};
        double best{TNumericLimits<double>::Max()};
        for (auto const& node : nodes) {
            if (node.hops != INDEX_NONE && node.team == receiver.team) {
                auto const distance{FVector::DistSquared(node.output, receiver.input)};
                if (distance <= node.range_squared && distance < best) {
                    best = distance;
                    nearest = &node;
                }
            }
        }
        if (nearest) {
            connect(*nearest, receiver.input, 0.7f);
        }
    }
    return lines;
}

void clear() {
    if (auto* batcher{previous_batcher.Get()}) {
        batcher->ClearBatch(batch_id);
    }
    previous_batcher.Reset();
    previous_lines.Reset();
}

void update(UWorld& world) {
    if (!enabled.IsSet()) {
        read_switch();
    }
    auto* batcher{world.GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent)};
    if (!batcher) {
        return;
    }
    auto lines{lines_for_world(world)};
    if (previous_batcher == batcher &&
        Algo::Compare(previous_lines, lines, [](auto const& a, auto const& b) {
            return a.Start == b.Start && a.End == b.End && a.Color == b.Color;
        })) {
        return;
    }
    clear();
    previous_batcher = batcher;
    if (!lines.IsEmpty()) {
        batcher->DrawLines(lines);
    }
    previous_lines = MoveTemp(lines);
}
}

void register_power_connection_preview() {
    power_preview::tick_handle =
        FWorldDelegates::OnWorldTickEnd.AddLambda([](UWorld* world, ELevelTick, float) {
            if (world->WorldType == EWorldType::Editor && GEditor &&
                world == GEditor->GetEditorWorldContext().World()) {
                power_preview::update(*world);
            }
        });
}
void unregister_power_connection_preview() {
    FWorldDelegates::OnWorldTickEnd.Remove(power_preview::tick_handle);
    power_preview::clear();
    power_preview::enabled.Reset();
}
void reload_power_connection_preview(UWorld& world) {
    power_preview::read_switch();
    power_preview::update(world);
    UE_LOG(LogS7LevelAuthoring,
           Display,
           TEXT("Power and collection previews: %d line segments."),
           power_preview::previous_lines.Num());
}
}
