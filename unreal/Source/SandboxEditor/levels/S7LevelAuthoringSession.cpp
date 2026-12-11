#include "SandboxEditor/levels/S7LevelAuthoringSession.h"

#include "SandboxEditor/levels/S7EntityGeometryExport.h"
#include "SandboxEditor/levels/S7LevelAuthoringActors.h"
#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"
#include "SandboxEditor/levels/S7LevelPlayableSetup.h"
#include "SandboxEditor/levels/S7SceneActors.h"
#include "SandboxEditor/levels/S7SchemePreviews.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/expected.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/identifiers.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/paths.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/sim/turrets/turret_weapon.h>
#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/infrastructure/WorldEntityProxies.h>
#include <SpaceGame/ships/capital/TestCapitalShipProxy.h>
#include <SpaceGame/ships/fighter/TestFighterProxy.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCore/PathConversion.h>
#include <SandboxCoreEngine/strings.h>

#include <Editor.h>
#include <Engine/Level.h>
#include <Engine/World.h>
#include <HAL/FileManager.h>
#include <Misc/FileHelper.h>
#include <Misc/Guid.h>
#include <Misc/PackageName.h>
#include <Misc/Paths.h>
#include <Misc/ScopeExit.h>
#include <ScopedTransaction.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <unordered_set>
#include <utility>

namespace ioj::editor {
namespace s7_level_authoring_session_detail {
static_assert(static_cast<sim::ResourceType>(EResourceType::Honey) == sim::ResourceType::Honey);
static_assert(static_cast<sim::ResourceType>(EResourceType::Pollen) == sim::ResourceType::Pollen);
static_assert(static_cast<sim::ResourceType>(EResourceType::Wax) == sim::ResourceType::Wax);
static_assert(static_cast<sim::ResourceType>(EResourceType::RoyalJelly) ==
              sim::ResourceType::RoyalJelly);

static ULevel const* rebuilding_level{};
auto id(FString const& name) -> levels::EntityId {
    return levels::EntityId{to_string(name)};
}
template <typename T>
auto authored_value(T const& value) {
    auto const underlying{value.get()};
    if constexpr (requires { underlying.value(); }) {
        return underlying.value();
    } else {
        return underlying;
    }
}
template <typename T>
auto optional(std::optional<T> const& value) {
    using Value = decltype(authored_value(std::declval<T>()));
    return value ? TOptional<Value>{authored_value(*value)} : TOptional<Value>{};
}
auto save_generated(FString const& path, FString const& source) -> S7AuthoringResult<void> {
    FString existing;
    if (FFileHelper::LoadFileToString(existing, *path) && existing == source) {
        return {};
    }

    auto const directory{FPaths::GetPath(path)};
    if (!IFileManager::Get().MakeDirectory(*directory, true)) {
        return ioj::err<S7AuthoringResult<void>>(
            FString::Printf(TEXT("Cannot create '%s' to write '%s'."), *directory, *path));
    }
    auto const temporary{path + TEXT(".") + FGuid::NewGuid().ToString()};
    if (!FFileHelper::SaveStringToFile(
            source, *temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {
        IFileManager::Get().Delete(*temporary);
        return ioj::err<S7AuthoringResult<void>>(
            FString::Printf(TEXT("Cannot write generated level file '%s'."), *path));
    }

    std::error_code error;
    std::filesystem::rename(*temporary, *path, error);
    if (error) {
        IFileManager::Get().Delete(*temporary);
        return ioj::err<S7AuthoringResult<void>>(
            FString::Printf(TEXT("Cannot replace '%s': %s"), *path, *to_fstring(error.message())));
    }

    return {};
}
}

auto s7_level_path(AS7LevelAuthoringDocument const& document) -> FString {
    if (document.source_path.IsEmpty()) {
        return {};
    }
    return FPaths::ConvertRelativePathToFull(repository_directory(), document.source_path);
}

auto s7_editor_config_path(AS7LevelAuthoringDocument const& document) -> FString {
    if (document.source_path.IsEmpty()) {
        return {};
    }
    return to_unreal_path(paths::editor_config(*FPaths::GetPath(s7_level_path(document))));
}

namespace {
auto read_level_ast(std::filesystem::path const& path, char const* export_name)
    -> S7AuthoringResult<s7::Ast> {
    return levels::authoring::DefinitionReader::for_level(path)
        .read_script_file(path, export_name)
        .transform_error(
            [](auto const& errors) { return to_fstring(levels::format_diagnostics(errors)); });
}

auto decode_editor_input(s7::Ast const& ast) -> S7AuthoringResult<levels::authoring::LevelInput> {
    auto input{levels::authoring::read_level_input(ast, ast.root)};
    if (!input) {
        FString errors;
        for (auto const& error : input.error()) {
            errors += to_fstring(error.node_path + ": " + error.message + "\n");
        }

        return ioj::err<S7AuthoringResult<levels::authoring::LevelInput>>(MoveTemp(errors));
    }

    return std::move(*input);
}
}

auto read_s7_editor_input(AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<levels::authoring::LevelInput> {
    return read_level_ast(*s7_editor_config_path(document), "scene").and_then(decode_editor_input);
}

auto read_s7_authored_input(AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<levels::authoring::LevelInput> {
    return read_level_ast(*s7_level_path(document), "level-definition").and_then(decode_editor_input);
}

auto read_s7_authored_settings(AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<settings::Settings> {
    return read_s7_authored_input(document)
        .transform([](levels::authoring::LevelInput&& input) { return std::move(input.settings); });
}

namespace {
auto copy_level_modules(TArray<FString> const& modules,
                        FString const& old_root,
                        FString const& root) -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;
    auto const old_name{FPaths::GetBaseFilename(old_root)};
    auto const name{FPaths::GetBaseFilename(root)};
    auto const directory{FPaths::GetPath(root)};
    auto& files{IFileManager::Get()};
    auto const source_prefix{FPaths::GetPath(old_root) / TEXT("")};
    for (auto const& module : modules) {
        FString text;
        if (!FFileHelper::LoadFileToString(text, *module)) {
            return ioj::err<Result>(FString::Printf(TEXT("Cannot read '%s'."), *module));
        }
        auto const relative{module.RightChop(source_prefix.Len())};
        auto const destination{FPaths::IsSamePath(module, old_root) ? root : directory / relative};
        if (files.FileExists(*destination)) {
            return ioj::err<Result>(
                FString::Printf(TEXT("Two modules would be copied to '%s'."), *destination));
        }
        // Imports resolve from the shared script root. Rebind literals naming local modules.
        for (auto const& dependency : modules) {
            auto const old_relative{dependency.RightChop(source_prefix.Len())};
            auto const new_relative{FPaths::IsSamePath(dependency, old_root) ? name + TEXT(".scm")
                                                                             : old_relative};
            auto const old_import{FString::Printf(TEXT("\"%s/%s\""), *old_name, *old_relative)};
            auto const new_import{FString::Printf(TEXT("\"%s/%s\""), *name, *new_relative)};
            text.ReplaceInline(*old_import, *new_import, ESearchCase::CaseSensitive);
        }
        auto saved{s7_level_authoring_session_detail::save_generated(destination, text)};
        if (!saved) {
            return saved;
        }
    }

    return {};
}

auto set_copy_identity(FString const& root, FString const& old_root, FString const& new_id)
    -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;
    auto& files{IFileManager::Get()};
    auto const directory{FPaths::GetPath(root)};
    auto const name{FPaths::GetBaseFilename(root)};
    auto const config{to_unreal_path(paths::editor_config(*directory))};
    auto const reader{levels::authoring::DefinitionReader::for_level(*root)};
    if (files.FileExists(*config)) {
        auto ast{reader.read_script_file(*config, "scene")};
        if (!ast) {
            return ioj::err<Result>(to_fstring(levels::format_diagnostics(ast.error())));
        }
        auto input{decode_editor_input(*ast)};
        if (!input) {
            return ioj::err<Result>(MoveTemp(input.error()));
        }
        input->id = levels::LevelId{to_string(new_id)};
        input->title = to_string(name);
        auto saved{s7_level_authoring_session_detail::save_generated(
            config, to_fstring(levels::authoring::emit_editor_level_source(*input)))};
        if (!saved) {
            return saved;
        }
    }

    auto definition{reader.read_level_file(*root)};
    if (!definition) {
        return ioj::err<Result>(to_fstring(levels::format_diagnostics(definition.error())));
    }
    if (definition->metadata().id.value != to_string(new_id)) {
        // Script-owned levels can compute their entire definition, including their ID.
        // Keep that authored module intact and publish the copy's identity at the entry point.
        auto const local_name{FPaths::GetCleanFilename(old_root)};
        auto const local_file{directory / local_name};
        if (!files.Move(*local_file, *root, false)) {
            return ioj::err<Result>(
                FString::Printf(TEXT("Cannot preserve the authored module as '%s'."), *local_file));
        }
        auto const entry{
            FString::Printf(TEXT("(import \"%s/%s\" (level-definition original))\n")
                                TEXT("(export level-definition)\n(define level-definition\n")
                                    TEXT("  (copy-with original (:id '%s) (:title \"%s\")))\n"),
                            *name,
                            *local_name,
                            *new_id,
                            *name)};
        auto saved{s7_level_authoring_session_detail::save_generated(root, entry)};
        if (!saved) {
            return saved;
        }
        definition = reader.read_level_file(*root);
        if (!definition) {
            return ioj::err<Result>(to_fstring(levels::format_diagnostics(definition.error())));
        }
    }

    return {};
}

auto create_copy_directory(FString const& parent,
                           FString const& map_name,
                           levels::LevelId const& source_id) -> S7AuthoringResult<FString> {
    FString name{map_name};
    for (int32 copy_number{1};; ++copy_number) {
        if (to_string(canonical_s7_level_entity_id(name, TEXTVIEW("level"))) != source_id.value) {
            auto const path{parent / name};
            std::error_code error;
            if (std::filesystem::create_directory(*path, error)) {
                return path;
            }
            if (error && error != std::errc::file_exists) {
                return ioj::err<S7AuthoringResult<FString>>(FString::Printf(
                    TEXT("Cannot create '%s': %s"), *path, *to_fstring(error.message())));
            }
        }

        name = map_name + TEXT("_Copy");
        if (copy_number > 1) {
            name += FString::FromInt(copy_number);
        }
    }
}
}

auto copy_s7_level_script(AS7LevelAuthoringDocument& document) -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;
    auto const old_root{s7_level_path(document)};
    auto const source{FPaths::GetPath(old_root)};
    auto const map_name{document.GetTypedOuter<UWorld>()->GetName()};
    auto& files{IFileManager::Get()};

    auto original{read_s7_authored_level(document)};
    if (!original) {
        return ioj::err<Result>(MoveTemp(original.error()));
    }
    if (document.needs_export && files.FileExists(*s7_editor_config_path(document)) &&
        !document.editor_source_matches()) {
        return ioj::err<Result>(TEXT("The saved scene changed outside the editor. Resolve the "
                                     "pending export before copying."));
    }

    auto reserved{
        create_copy_directory(FPaths::GetPath(source), map_name, original->metadata().id)};
    if (!reserved) {
        return ioj::err<Result>(MoveTemp(reserved.error()));
    }
    auto const& directory{*reserved};
    auto const name{FPaths::GetCleanFilename(directory)};
    auto const root{directory / (name + TEXT(".scm"))};
    auto const new_id{canonical_s7_level_entity_id(name, TEXTVIEW("level"))};

    bool complete{};
    ON_SCOPE_EXIT {
        if (!complete && !files.DeleteDirectory(*directory, false, true)) {
            UE_LOG(LogS7LevelAuthoring,
                   Error,
                   TEXT("Could not remove incomplete script copy '%s'."),
                   *directory);
        }
    };

    TArray<FString> modules;
    files.FindFilesRecursive(modules, *source, TEXT("*.scm"), true, false);
    if (auto copied{copy_level_modules(modules, old_root, root)}; !copied) {
        return copied;
    }
    if (auto identified{set_copy_identity(root, old_root, new_id)}; !identified) {
        return identified;
    }

    // Computed import paths may still name the original level. Never publish a shared link.
    auto const reader{levels::authoring::DefinitionReader::for_level(*root)};
    for (auto const& module : modules) {
        s7::ModuleInput source_dependency{*module};
        auto independent{reader.read_script_file(*root, "level-definition", &source_dependency)};
        if (!independent) {
            return ioj::err<Result>(to_fstring(levels::format_diagnostics(independent.error())));
        }
        if (source_dependency.imported) {
            return ioj::err<Result>(
                FString::Printf(TEXT("The copied level still imports '%s'. Use a literal module "
                                     "path so the copy can be relinked."),
                                *module));
        }
    }

    document.source_path =
        FPaths::GetPath(FPaths::GetPath(document.source_path)) / name / (name + TEXT(".scm"));
    document.remember_editor_source();
    complete = true;
    return {};
}

auto find_level_authoring_document(ULevel const& level)
    -> S7AuthoringResult<AS7LevelAuthoringDocument*> {
    AS7LevelAuthoringDocument* result{};
    for (auto const actor : level.Actors) {
        if (auto* document{Cast<AS7LevelAuthoringDocument>(actor.Get())}; IsValid(document)) {
            if (result) {
                return ioj::err<S7AuthoringResult<AS7LevelAuthoringDocument*>>(
                    TEXT("The level contains multiple S7 authoring documents."));
            }
            result = document;
        }
    }

    return result;
}

auto find_linked_level_document(ULevel const& level)
    -> S7AuthoringResult<AS7LevelAuthoringDocument*> {
    return find_level_authoring_document(level).transform([](AS7LevelAuthoringDocument* document) {
        return document && !document->source_path.IsEmpty() ? document : nullptr;
    });
}

void unlink_s7_level(AS7LevelAuthoringDocument& document) {
    FScopedTransaction transaction{NSLOCTEXT("S7LevelAuthoring", "Unlink", "Unlink Level Script")};
    document.Modify();
    document.source_path.Reset();
    document.editor_source_hash.Reset();
    document.set_needs_export(false);
    refresh_scheme_previews(*document.GetWorld());
}

namespace {
auto collect_editor_scene(ULevel const& level,
                          AS7LevelAuthoringDocument const& document,
                          levels::authoring::LevelInput& input,
                          TArray<FS7LevelEntityBinding>& changed_bindings)
    -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;

    using namespace s7_level_authoring_session_detail;
    auto boxes{
        FLevelCollisionHost::export_static_collision(level, document.level_config->collision_grid)};
    if (!boxes) {
        return ioj::err<Result>(std::move(boxes.error()));
    }

    input.static_collision = std::move(*boxes);
    auto const previous_entities{std::exchange(input.entities, {})};
    input.player = {};
    input.camera.reset();
    TMap<AActor const*, FString> bound;
    for (auto const& binding : document.entities) {
        if (IsValid(binding.actor)) {
            bound.Add(binding.actor, binding.id);
        }
    }
    TMap<AActor const*, levels::EntityId> ids;
    TSet<FString> names;
    auto const collected{SceneActors{level}.for_each_scene_actor(
        [&](auto& actor, levels::EntityArchetype archetype) -> Result {
            using Actor = std::remove_reference_t<decltype(actor)>;
            auto const* known{bound.Find(&actor)};
            if (!actor.export_to_script && !known) {
                return {};
            }

            auto const name{s7_actor_script_id(actor, known)};
            if (!is_canonical_s7_level_entity_id(name) || names.Contains(name)) {
                return ioj::err<Result>(
                    FString::Printf(TEXT("Invalid or duplicate entity ID '%s'. Rename the entity "
                                         "or change its Outliner label."),
                                    *name));
            }

            names.Add(name);
            auto const entity_id{id(name)};
            ids.Add(&actor, entity_id);
            if (!known || *known != name) {
                changed_bindings.Add({.id = name, .actor = &actor});
            }

            if (!actor.export_to_script) {
                return {};
            }

            auto rotation{actor.GetActorRotation()};
            if constexpr (std::is_same_v<Actor, ATestFighterProxy>) {
                rotation.Roll = 0.;
            }

            double time{};
            if constexpr (!std::is_same_v<Actor, ATestSpaceShip>) {
                time = actor.spawn_time_seconds;
            }

            auto const spawn_at{NonNegativeFinite<double>::try_make(time)};
            if (!spawn_at) {
                return ioj::err<Result>(FString::Printf(
                    TEXT("Entity '%s' requires a finite nonnegative spawn time."), *name));
            }

            std::optional<Team> team;
            if (!levels::is_unowned(archetype)) {
                team = to_native(actor.get_team());
            }

            levels::EntitySpawnDefinition entity{
                .id = entity_id,
                .archetype = archetype,
                .team = team,
                .position = Vector3d{actor.GetActorLocation()},
                .rotation = {rotation.Pitch, rotation.Yaw, rotation.Roll},
                .spawn_time_seconds = *spawn_at};
            TCHAR const* invalid_field{};
            auto const convert{[&]<typename T, typename U>(std::optional<T>& output,
                                                           TOptional<U> const& value,
                                                           TCHAR const* field) {
                if (!value.IsSet()) {
                    return true;
                }
                output = T::try_make(typename T::value_type{*value});
                if (!output) {
                    invalid_field = field;
                }

                return output.has_value();
            }};
            auto const previous_entity{[&]() -> levels::EntitySpawnDefinition const* {
                auto const source_id{known ? id(*known) : entity_id};
                auto const previous{std::ranges::find(
                    previous_entities, source_id, &levels::EntitySpawnDefinition::id)};
                return previous != previous_entities.end() && previous->archetype == archetype
                         ? &*previous
                         : nullptr;
            }};

            bool valid{true};
            if constexpr (std::is_same_v<Actor, ATestSpaceShip>) {
                if (!document.use_observer_camera && !input.player.value.empty()) {
                    return ioj::err<Result>(TEXT("Multiple exported players. Export one player or "
                                                 "select an observer camera."));
                }

                input.player = entity_id;
                valid = convert(entity.health, actor.health_override, TEXT("health"));
            } else if constexpr (std::is_same_v<Actor, ATestCapitalShipProxy>) {
                valid =
                    convert(entity.health, actor.health, TEXT("health")) &&
                    convert(entity.initial_spawn_delay,
                            actor.initial_spawn_delay,
                            TEXT("initial spawn delay")) &&
                    convert(entity.spawn_cooldown, actor.spawn_cooldown, TEXT("spawn cooldown"));
            } else if constexpr (std::is_same_v<Actor, ATestStaticTurretsProxy>) {
                if (actor.weapon == ETurretWeapon::Beam) {
                    entity.weapon = sim::TurretWeapon::Beam;
                }

                if (auto const* previous{previous_entity()}) {
                    entity.beam = previous->beam;
                    entity.beam_radius = previous->beam_radius;
                }

                valid = convert(entity.health, actor.health, TEXT("health")) &&
                        convert(entity.laser_damage, actor.laser_damage, TEXT("laser damage"));
            } else if constexpr (std::is_same_v<Actor, APowerProxyBase>) {
                entity.power_node_mode = actor.node_mode() == EPowerNodeMode::Relay
                                           ? sim::PowerNodeMode::Relay
                                           : sim::PowerNodeMode::Generator;
            } else if constexpr (std::is_same_v<Actor, AResourceBuildingProxy>) {
                entity.resource_building_mode =
                    actor.resource_building_mode == EResourceBuildingMode::Producer
                        ? sim::ResourceBuildingMode::Producer
                        : sim::ResourceBuildingMode::Consumer;
                entity.resource_type = static_cast<sim::ResourceType>(actor.resource_type);
            } else if constexpr (std::is_same_v<Actor, AResourceDepositProxy>) {
                entity.resource_type = static_cast<sim::ResourceType>(actor.resource_type);
            }

            if constexpr (std::is_base_of_v<ATestFighterProxy, Actor>) {
                if (auto const* previous{previous_entity()}) {
                    entity.health = previous->health;
                }
            }

            if (!valid) {
                return ioj::err<Result>(FString::Printf(
                    TEXT("Entity '%s' has an invalid %s override."), *name, invalid_field));
            }

            input.entities.push_back(std::move(entity));
            return {};
        })};
    if (!collected) {
        return collected;
    }

    std::ranges::sort(input.entities, {}, &levels::EntitySpawnDefinition::id);
    if (document.use_observer_camera) {
        input.player = {};
        input.camera = levels::LevelCameraDefinition{.offset_direction =
                                                         Vector3d{document.camera.offset_direction},
                                                     .distance = document.camera.distance};
        for (auto const actor : document.camera.targets) {
            auto const* entity{ids.Find(actor)};
            if (!entity) {
                return ioj::err<Result>(
                    TEXT("Export the camera target or select a bound level actor."));
            }

            input.camera->target_entity_ids.push_back(*entity);
        }
    }

    return {};
}
}

auto s7_scene_needs_export(AS7LevelAuthoringDocument const& document) -> S7AuthoringResult<bool> {
    using Result = S7AuthoringResult<bool>;
    if (!document.needs_export) {
        return false;
    }

    s7::ModuleInput baseline{*s7_editor_config_path(document)};
    std::filesystem::path const path{*s7_level_path(document)};
    auto definition{levels::authoring::DefinitionReader::for_level(path).read_script_file(
        path, "level-definition", &baseline)};
    if (!definition) {
        return ioj::err<Result>(to_fstring(levels::format_diagnostics(definition.error())));
    }

    return baseline.imported;
}

namespace {
auto export_source_conflict(AS7LevelAuthoringDocument const& document) -> FString {
    if (document.editor_source_matches()) {
        return {};
    }

    auto const path{s7_editor_config_path(document)};
    if (!IFileManager::Get().FileExists(*path)) {
        return FString::Printf(
            TEXT("Cannot export because %s is missing. Restore the file before exporting."), *path);
    }
    return FString::Printf(TEXT("Cannot export because %s differs from the version remembered by "
                                "this map. Use Force Export from Scene to keep the current "
                                "placements, or rebuild from script to use the saved placements."),
                           *path);
}

struct PreparedExport {
    FString source;
    levels::LevelDefinition definition;
    TArray<FS7LevelEntityBinding> bindings;
};

auto prepare_export(ULevel const& level, AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<PreparedExport> {
    using Result = S7AuthoringResult<PreparedExport>;
    if (!IsValid(document.level_config)) {
        return ioj::err<Result>(
            TEXT("Shared level asset unavailable. Link the level script to restore its "
                 "asset reference."));
    }

    auto ast{read_level_ast(*s7_editor_config_path(document), "scene")};
    if (!ast) {
        return ioj::err<Result>(
            TEXT("Cannot read the editor baseline. Check the linked level script and "
                 "editor-config.scm.\n") +
            ast.error());
    }

    auto input{decode_editor_input(*ast)};
    if (!input) {
        return ioj::err<Result>(std::move(input.error()));
    }
    TArray<FS7LevelEntityBinding> bindings;
    auto collected{collect_editor_scene(level, document, *input, bindings)};
    if (!collected) {
        return ioj::err<Result>(std::move(collected.error()));
    }

    auto const source{levels::authoring::emit_editor_level_source(*input)};
    s7::ModuleInput baseline{*s7_editor_config_path(document), source};
    std::filesystem::path const path{*s7_level_path(document)};
    auto definition{
        levels::authoring::DefinitionReader::for_level(path).read_level_file(path, &baseline)};
    if (!definition) {
        auto message{to_fstring(levels::format_diagnostics(definition.error()))};
        if (std::ranges::any_of(definition.error(), [](auto const& diagnostic) {
                return diagnostic.code == levels::DiagnosticCode::DuplicateEntityId;
            })) {
            message += TEXT(
                "\nRename the duplicate entity ID or disable Export on the script-owned actor.");
        }

        return ioj::err<Result>(MoveTemp(message));
    }

    if (!baseline.imported) {
        return ioj::err<Result>(TEXT(
            "Import the editor-config.scm scene in the linked level script before exporting."));
    }

    auto compiled{validate_playable_s7_definition(*definition, *document.level_config)};
    if (!compiled) {
        return ioj::err<Result>(std::move(compiled.error()));
    }

    return ioj::ok<Result>(to_fstring(source), std::move(*definition), MoveTemp(bindings));
}
}
auto check_s7_scene(ULevel const& level, AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<levels::LevelDefinition> {
    if (IsValid(document.level_config)) {
        warn_about_missing_entity_sockets(*document.level_config);
        if (auto errors{check_entity_collision_meshes(*document.level_config)}; !errors.IsEmpty()) {
            UE_LOG(LogS7LevelAuthoring, Warning, TEXT("Check Scene: %s"), *errors);
        }
    }

    auto conflict{export_source_conflict(document)};
    auto prepared{prepare_export(level, document)};
    if (!prepared) {
        auto message{std::move(prepared.error())};
        if (!conflict.IsEmpty()) {
            message += TEXT("\n") + conflict;
        }
        return ioj::err<S7AuthoringResult<levels::LevelDefinition>>(MoveTemp(message));
    }
    if (!conflict.IsEmpty()) {
        return ioj::err<S7AuthoringResult<levels::LevelDefinition>>(MoveTemp(conflict));
    }
    return ioj::ok<S7AuthoringResult<levels::LevelDefinition>>(std::move(prepared->definition));
}
auto export_s7_editor_config(ULevel& level, AS7LevelAuthoringDocument& document,
                             ExportPolicy policy)
    -> S7AuthoringResult<void> {
    if (document.source_path.IsEmpty()) {
        return ioj::err<S7AuthoringResult<void>>(
            TEXT("Link a level script before exporting the scene."));
    }
    if (policy == ExportPolicy::PreserveSource && !document.editor_source_matches()) {
        document.set_needs_export(true);
        return ioj::err<S7AuthoringResult<void>>(
            TEXT("The editor-config source changed. Import the source "
                 "before exporting scene edits."));
    }

    auto prepared{prepare_export(level, document)};
    if (!prepared) {
        document.set_needs_export(true);
        return ioj::err<S7AuthoringResult<void>>(std::move(prepared.error()));
    }

    auto saved{s7_level_authoring_session_detail::save_generated(s7_editor_config_path(document),
                                                                 prepared->source)};
    auto const& bindings{prepared->bindings};
    if (saved &&
        (!bindings.IsEmpty() || document.entities.ContainsByPredicate(
                                    [](auto const& value) { return !IsValid(value.actor); }))) {
        FScopedTransaction transaction{
            NSLOCTEXT("S7LevelAuthoring", "BindExport", "Bind exported actors")};
        document.Modify();
        document.entities.RemoveAll([](auto const& value) { return !IsValid(value.actor); });
        for (auto const& binding : bindings) {
            auto* existing{document.entities.FindByPredicate(
                [&](auto const& entry) { return entry.actor == binding.actor; })};
            if (existing) {
                existing->id = binding.id;
            } else {
                binding.actor->Modify();
                binding.actor->bIsEditorOnlyActor = true;
                document.entities.Add(binding);
            }
        }
    }

    if (saved && document.remember_editor_source()) {
        document.MarkPackageDirty();
    }

    document.set_needs_export(!saved);
    return saved;
}

auto read_s7_authored_level(AS7LevelAuthoringDocument const& document)
    -> S7AuthoringResult<levels::LevelDefinition> {
    if (document.source_path.IsEmpty()) {
        return ioj::err<S7AuthoringResult<levels::LevelDefinition>>(
            TEXT("This level has no linked script."));
    }
    std::filesystem::path const path{*s7_level_path(document)};
    return levels::authoring::DefinitionReader::for_level(path)
        .read_level_file(path)
        .transform_error(
            [](auto const& errors) { return to_fstring(levels::format_diagnostics(errors)); });
}

auto set_up_s7_level(ULevel& level, LevelSetup operation, FString source_path)
    -> S7AuthoringResult<AS7LevelAuthoringDocument*> {
    using Result = S7AuthoringResult<AS7LevelAuthoringDocument*>;

    auto existing{find_level_authoring_document(level)};
    if (!existing) {
        return existing;
    }

    if (operation == LevelSetup::Create && *existing && !(*existing)->source_path.IsEmpty()) {
        return ioj::err<Result>(TEXT("This map already has a linked level script."));
    }

    auto const map_name{FPackageName::GetShortName(level.GetOutermost()->GetName())};
    auto const root{source_path.IsEmpty()
                        ? to_unreal_path(paths::level_script(*level_scripts_directory(), *map_name))
                        : FPaths::ConvertRelativePathToFull(source_path)};
    FString relative{root};
    auto const repository{repository_directory()};
    if (!FPaths::IsUnderDirectory(root, repository) ||
        !FPaths::MakePathRelativeTo(relative, *repository)) {
        return ioj::err<Result>(TEXT("Select a level script inside this repository."));
    }

    auto* resources{s7_level_config::load_canonical()};
    if (!IsValid(resources)) {
        return ioj::err<Result>(TEXT("Canonical level resources are unavailable."));
    }

    auto const human_exists{IFileManager::Get().FileExists(*root)};
    auto const directory{FPaths::GetPath(root)};
    if (FPaths::GetCleanFilename(directory) != FPaths::GetBaseFilename(root)) {
        return ioj::err<Result>(TEXT("Choose a level script stored as <level>/<level>.scm."));
    }

    auto const baseline_path{to_unreal_path(paths::editor_config(*directory))};
    auto const baseline_existed{IFileManager::Get().FileExists(*baseline_path)};
    if (operation == LevelSetup::Link) {
        auto definition{
            levels::authoring::DefinitionReader::for_level(*root).read_level_file(*root)};
        if (!definition) {
            return ioj::err<Result>(to_fstring(levels::format_diagnostics(definition.error())));
        }

        auto valid{validate_playable_s7_definition(*definition, *resources)};
        if (!valid) {
            return ioj::err<Result>(std::move(valid.error()));
        }
    } else {
        if (human_exists || baseline_existed) {
            return ioj::err<Result>(
                TEXT("Level files already exist. Use Link Existing Script to select "
                     "the level script."));
        }

        levels::authoring::LevelInput input{
            .id = levels::LevelId{to_string(
                canonical_s7_level_entity_id(map_name, TEXTVIEW("level")))},
            .title = to_string(map_name)};
        auto saved{s7_level_authoring_session_detail::save_generated(
            baseline_path, to_fstring(levels::authoring::emit_editor_level_source(input)))};
        if (!saved) {
            return ioj::err<Result>(std::move(saved.error()));
        }

        auto const source{to_fstring(levels::authoring::emit_editable_level_source(
            to_string(to_unreal_path(paths::editor_config(*FPaths::GetBaseFilename(root))))))};
        if (!FFileHelper::SaveStringToFile(source,
                                           *root,
                                           FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                           &IFileManager::Get(),
                                           FILEWRITE_NoReplaceExisting)) {
            IFileManager::Get().Delete(*baseline_path);
            return ioj::err<Result>(
                TEXT("Could not create the level script. Choose an unused name."));
        }
    }

    FScopedTransaction transaction{NSLOCTEXT("S7LevelAuthoring", "Link", "Link Level Script")};
    auto* document{*existing ? *existing
                             : Cast<AS7LevelAuthoringDocument>(
                                   GEditor->AddActor(&level,
                                                     AS7LevelAuthoringDocument::StaticClass(),
                                                     FTransform::Identity,
                                                     true,
                                                     RF_Transactional,
                                                     false))};
    FString failure{TEXT("Could not create the S7 authoring document.")};
    if (IsValid(document)) {
        auto const old_resources{document->level_config};
        auto const previous{document->source_path};
        document->Modify();
        document->source_path = relative;
        document->level_config = resources;
        auto setup{set_up_playable_s7_level(level, *document)};
        if (setup) {
            if (operation == LevelSetup::Create) {
                document->set_needs_export(level.Actors.ContainsByPredicate([](auto const actor) {
                    if (!IsValid(actor)) {
                        return false;
                    }

                    auto const resolved{resolve_s7_level_actor(*actor)};
                    return resolved && resolved->export_to_script;
                }));
            } else if (previous != relative) {
                document->set_needs_export(false);
            }
            document->remember_editor_source();
            refresh_s7_proxy_settings(level, *document);
            refresh_scheme_previews(*level.GetWorld());
            return document;
        }
        failure = setup.error();
        document->source_path = previous;
        document->level_config = old_resources;
        if (!*existing) {
            document->Destroy();
        }
    }

    transaction.Cancel();
    if (operation == LevelSetup::Create) {
        IFileManager::Get().Delete(*root);
        IFileManager::Get().Delete(*baseline_path);
    }

    return ioj::err<Result>(MoveTemp(failure));
}

auto s7_rebuild_targets(ULevel const& level, AS7LevelAuthoringDocument const& document)
    -> FS7RebuildTargets {
    FS7RebuildTargets targets;
    TSet<AActor*> bound;
    for (auto const& entry : document.entities) {
        if (IsValid(entry.actor) && entry.actor->GetLevel() == &level) {
            bound.Add(entry.actor.Get());
            targets.bound.Add(entry.actor.Get());
        }
    }
    SceneActors{level}.for_each_scene_actor([&](auto& proxy, auto) {
        if (proxy.export_to_script && !bound.Contains(&proxy)) {
            targets.unexported.Add(&proxy);
        }
    });
    return targets;
}

bool is_rebuilding_s7_level(ULevel const& level) {
    return s7_level_authoring_session_detail::rebuilding_level == &level;
}

auto import_s7_level(ULevel& level, AS7LevelAuthoringDocument& document, RebuildPolicy policy)
    -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;

    using namespace s7_level_authoring_session_detail;
    auto targets{s7_rebuild_targets(level, document)};
    bool const was_pending{document.needs_export};
    if (policy == RebuildPolicy::PreserveEdits && (was_pending || !targets.unexported.IsEmpty())) {
        return ioj::err<Result>(
            TEXT("There are unexported scene changes. Use Export Scene to keep them or "
                 "Force Rebuild from Script to discard them."));
    }

    if (!IsValid(document.level_config)) {
        return ioj::err<Result>(TEXT("Cannot rebuild without the shared level asset."));
    }

    s7::ModuleInput module{*s7_editor_config_path(document)};
    std::filesystem::path const path{*s7_level_path(document)};
    auto definition{
        levels::authoring::DefinitionReader::for_level(path).read_level_file(path, &module)};
    if (!definition) {
        return ioj::err<Result>(to_fstring(levels::format_diagnostics(definition.error())));
    }

    auto baseline{module.imported ? read_s7_editor_input(document)
                                  : ioj::ok<S7AuthoringResult<levels::authoring::LevelInput>>()};
    if (!baseline) {
        return ioj::err<Result>(std::move(baseline.error()));
    }

    auto const& viewpoint{module.imported ? baseline->camera : definition->camera()};
    auto entities{baseline->entities};
    std::unordered_set<levels::EntityId> ids;
    for (auto const& entity : entities) {
        if (!ids.insert(entity.id).second) {
            return ioj::err<Result>(TEXT("Duplicate entity ID in the editor baseline."));
        }
    }

    auto const baseline_count{entities.size()};
    for (auto const& entity : definition->entities()) {
        if (ids.insert(entity.id).second) {
            entities.push_back(entity);
        }
    }

    if (viewpoint) {
        for (auto const& target : viewpoint->target_entity_ids) {
            if (!ids.contains(target)) {
                return ioj::err<Result>(FString::Printf(TEXT("Unknown camera target '%s'."),
                                                        *to_fstring(target.value)));
            }
        }
    }

    for (auto const& entity : entities) {
        if (!IsValid(s7_level_actor_class(entity, *document.level_config))) {
            return ioj::err<Result>(
                FString::Printf(TEXT("No editor class for '%s'."), *to_fstring(entity.id.value)));
        }
    }
    TMap<FString, AActor*> previous_actors;
    for (auto const& binding : document.entities) {
        if (IsValid(binding.actor) && binding.actor->GetLevel() == &level) {
            previous_actors.Add(binding.id, binding.actor.Get());
        }
    }

    FScopedTransaction transaction{NSLOCTEXT("S7LevelAuthoring", "Rebuild", "Rebuild S7 Scene")};
    cache_scheme_preview_settings(*level.GetWorld(), definition->settings());
    TGuardValue<ULevel const*> const rebuilding{rebuilding_level, &level};
    level.Modify();
    TArray<FS7LevelEntityBinding> bindings;
    for (auto const& entity : entities) {
        auto const name{to_fstring(entity.id.value)};
        auto const export_entity{static_cast<size_t>(bindings.Num()) < baseline_count};
        auto* type{s7_level_actor_class(entity, *document.level_config)};
        FTransform const transform{
            FRotator{entity.rotation.pitch, entity.rotation.yaw, entity.rotation.roll},
            FVector{entity.position.x(), entity.position.y(), entity.position.z()}};
        auto* actor{GEditor->AddActor(&level, type, transform, true, RF_Transactional, false)};
        if (!IsValid(actor)) {
            for (auto const& spawned : bindings) {
                spawned.actor->Destroy();
            }

            document.set_needs_export(was_pending);
            transaction.Cancel();
            return ioj::err<Result>(FString::Printf(TEXT("Could not materialize '%s'."), *name));
        }
        actor->Modify();
        actor->bIsEditorOnlyActor = true;
        auto const team{to_unreal(entity.team.value_or(Team::White))};
        auto& config{*document.level_config};
        SceneActors::visit_archetype(entity.archetype, [&]<typename Actor>() {
            auto& proxy{*CastChecked<Actor>(actor)};
            proxy.export_to_script = export_entity;
            proxy.set_team(team);

            if constexpr (!std::is_same_v<Actor, ATestSpaceShip>) {
                proxy.spawn_time_seconds = entity.spawn_time_seconds.get();
            }

            if constexpr (std::is_same_v<Actor, ATestSpaceShip>) {
                proxy.health_override = optional(entity.health);
            } else if constexpr (std::is_same_v<Actor, ATestCapitalShipProxy>) {
                proxy.health = optional(entity.health);
                proxy.initial_spawn_delay = optional(entity.initial_spawn_delay);
                proxy.spawn_cooldown = optional(entity.spawn_cooldown);
            } else if constexpr (std::is_same_v<Actor, ATestStaticTurretsProxy>) {
                proxy.set_level_config_asset(&config);
                proxy.health = optional(entity.health);
                proxy.laser_damage = optional(entity.laser_damage);
                proxy.weapon = entity.weapon == sim::TurretWeapon::Beam ? ETurretWeapon::Beam
                                                                        : ETurretWeapon::Projectile;
                proxy.set_script_preview_range(entity.beam ? optional(entity.beam->max_distance)
                                                           : TOptional<float>{});
            } else if constexpr (std::is_same_v<Actor, AResourceBuildingProxy>) {
                proxy.resource_building_mode =
                    entity.resource_building_mode == sim::ResourceBuildingMode::Producer
                        ? EResourceBuildingMode::Producer
                        : EResourceBuildingMode::Consumer;
                proxy.resource_type = static_cast<EResourceType>(entity.resource_type);
            } else if constexpr (std::is_same_v<Actor, AResourceDepositProxy>) {
                proxy.resource_type = static_cast<EResourceType>(entity.resource_type);
            } else {
                static_assert(std::is_base_of_v<ATestFighterProxy, Actor>,
                              "Handle this actor's import overrides.");
            }
        });
        actor->SetActorTransform(transform);
        actor->RerunConstructionScripts();
        actor->PostEditMove(true);
        auto const team_folder{
            entity.team ? StaticEnum<ETestTeam>()->GetNameStringByValue(std::to_underlying(team))
                        : FString{TEXT("Unowned")}};
        restore_s7_proxy_identity(*actor, name, previous_actors.FindRef(name), team_folder);
        bindings.Add({.id = name, .actor = actor});
    }

    document.Modify();
    targets.bound.Append(targets.unexported);
    for (auto* actor : targets.bound) {
        actor->Modify();
        level.OwningWorld->EditorDestroyActor(actor, true);
    }

    document.entities = MoveTemp(bindings);
    set_s7_proxy_settings(level, document, definition->settings());
    refresh_s7_proxy_labels(level);
    document.use_observer_camera = viewpoint.has_value();
    document.camera.targets.Reset();
    if (viewpoint) {
        auto const& camera{*viewpoint};
        document.camera.distance = camera.distance;
        document.camera.offset_direction = FVector{
            camera.offset_direction.x(), camera.offset_direction.y(), camera.offset_direction.z()};
        for (auto const& target : camera.target_entity_ids) {
            auto const* binding{document.entities.FindByPredicate(
                [&](auto const& entry) { return entry.id == to_fstring(target.value); })};
            check(binding);
            document.camera.targets.Add(binding->actor);
        }
    }

    document.remember_editor_source();
    document.set_needs_export(false);
    return {};
}
}
