#include <ioj/constrained_numbers.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/turrets/turret_weapon.h>
#include <SandboxEditor/levels/S7EntityGeometryExport.h>
#include <SandboxEditor/levels/S7LevelAuthoringDocument.h>
#include <SandboxEditor/levels/S7LevelAuthoringMode.h>
#include <SandboxEditor/levels/S7LevelAuthoringSession.h>
#include <SandboxEditor/levels/S7LevelPlayableSetup.h>
#include <SpaceGame/defences/spinners/TestTubeSpinnerProxy.h>
#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGame/infrastructure/WorldEntityProxies.h>
#include <SpaceGame/ships/capital/TestCapitalShipProxy.h>
#include <SpaceGame/ships/fighter/TestFighterProxy.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/ships/repair_craft/RepairCraftProxy.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>

#include <SandboxCoreEngine/strings.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Components/SceneComponent.h>
#include <Components/StaticMeshComponent.h>
#include <CQTest.h>
#include <Editor.h>
#include <Editor/UnrealEdEngine.h>
#include <EditorModeManager.h>
#include <Engine/Level.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <Engine/World.h>
#include <FileHelpers.h>
#include <HAL/FileManager.h>
#include <IDetailTreeNode.h>
#include <IPropertyRowGenerator.h>
#include <Materials/MaterialInterface.h>
#include <Misc/FileHelper.h>
#include <Misc/Guid.h>
#include <Misc/PackageName.h>
#include <Misc/Paths.h>
#include <Misc/ScopeExit.h>
#include <PropertyEditorModule.h>
#include <PropertyHandle.h>
#include <ScopedTransaction.h>
#include <Tests/AutomationEditorCommon.h>
#include <UnrealEdGlobals.h>
#include <UObject/ObjectSaveContext.h>
#include <UObject/UObjectGlobals.h>

#include <algorithm>
#include <array>
#include <expected>
#include <optional>
#include <string_view>

namespace s7_level_authoring_tests {
template <typename Proxy>
void set_custom_name(Proxy& proxy, FName name) {
    proxy.custom_name = name;
    FPropertyChangedEvent change{FindFProperty<FProperty>(proxy.GetClass(), TEXT("custom_name"))};
    proxy.PostEditChangeProperty(change);
}

struct FTemporarySourceDirectory {
    FTemporarySourceDirectory() {
        IFileManager::Get().MakeDirectory(*FPaths::Combine(path, TEXT("Authoring")), true);
        auto const settings{FPaths::Combine(path, TEXT("Settings"))};
        IFileManager::Get().MakeDirectory(*settings, true);
        IFileManager::Get().Copy(*FPaths::Combine(settings, TEXT("entity-geometry.scm")),
                                 *ioj::editor::entity_geometry_path());
        FFileHelper::SaveStringToFile(TEXT(
                                          R"scm((export game-settings)
(define game-settings
  (settings
    :entity-geometry (module-ref (import-module "Settings/entity-geometry.scm") 'entity-geometry)
    :tick (tick :tick-rate 75))))scm"),
                                      *FPaths::Combine(settings, TEXT("level-defaults.scm")));
    }
    ~FTemporarySourceDirectory() { IFileManager::Get().DeleteDirectory(*path, false, true); }

    auto root() const -> FString { return FPaths::Combine(path, TEXT("Authoring/Authoring.scm")); }

    FString path{FPaths::Combine(FPaths::ProjectSavedDir(),
                                 TEXT("Automation"),
                                 TEXT("S7LevelAuthoring"),
                                 FGuid::NewGuid().ToString())};
};

template <typename Value>
auto assert_success(FAutomationTestBase& test,
                    TCHAR const* description,
                    std::expected<Value, FString> const& result) -> bool {
    if (test.TestTrue(description, result.has_value())) {
        return true;
    }

    test.AddError(result.error());
    return false;
}

auto write_source(FString const& path, FString const& source) -> bool {
    return FFileHelper::SaveStringToFile(
        source, *path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool edit_team_in_details(TArray<UObject*> const& selection, FString const& team) {
    auto& module{FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor")};
    auto rows{module.CreatePropertyRowGenerator({})};
    rows->SetObjects(selection);
    auto nodes{rows->GetRootTreeNodes()};
    while (!nodes.IsEmpty()) {
        auto node{nodes.Pop()};
        if (node->GetNodeName() == TEXT("team")) {
            auto handle{node->CreatePropertyHandle()};
            return handle && handle->SetValueFromFormattedString(team) == FPropertyAccess::Success;
        }
        TArray<TSharedRef<IDetailTreeNode>> children;
        node->GetChildren(children);
        nodes.Append(children);
    }

    return false;
}

auto binding(AS7LevelAuthoringDocument& document, FString const& id) -> FS7LevelEntityBinding* {
    return document.entities.FindByPredicate([id](auto const& entry) { return entry.id == id; });
}

auto entity(ioj::levels::LevelDefinition const& definition, std::string_view const id)
    -> ioj::levels::EntitySpawnDefinition const* {
    auto const entities{definition.entities()};
    auto const found{
        std::ranges::find_if(entities, [id](auto const& value) { return value.id.value == id; })};
    return found == entities.end() ? nullptr : &*found;
}
struct FComposedLevelFixture {
    UWorld* world;
    AS7LevelAuthoringDocument* document;
    FString generated_path;
    FString human_source;
    ioj::levels::LevelDefinition definition;
};

auto make_composed_fixture(FAutomationTestBase& test, FTemporarySourceDirectory const& directory)
    -> std::optional<FComposedLevelFixture> {
    using namespace ioj::levels;
    using ioj::Team;
    auto* const world{FAutomationEditorCommonUtils::CreateNewMap()};
    if (!test.TestNotNull(TEXT("Editor world"), world)) {
        return std::nullopt;
    }

    auto& level{*world->GetCurrentLevel()};
    auto created{
        ioj::editor::set_up_s7_level(level, ioj::editor::LevelSetup::Create, directory.root())};
    if (!assert_success(test, TEXT("Create authoring document"), created)) {
        return std::nullopt;
    }

    auto& document{**created};
    auto baseline{ioj::editor::read_s7_editor_input(document)};
    if (!assert_success(test, TEXT("Read generated baseline"), baseline)) {
        return std::nullopt;
    }
    baseline->id = LevelId{"export-test"};
    baseline->title = "Export test";
    baseline->player = EntityId{"player"};
    baseline->entities = {
        {.id = EntityId{"player"}, .archetype = EntityArchetype::PlayerFighter, .team = Team::Blue},
        {.id = EntityId{"capital"},
         .archetype = EntityArchetype::CapitalShip,
         .team = Team::Red,
         .position = {100000., 0., 0.}},
        {.id = EntityId{"turret"},
         .archetype = EntityArchetype::StaticTurret,
         .team = Team::Blue,
         .position = {-100000., 0., 0.},
         .beam = BeamWeaponOverrides{.damage_per_second = ioj::NonNegativeFinite<float>{7.5f},
                                     .max_distance = ioj::NonNegativeFinite<float>{2300.f}},
         .beam_radius = ioj::PositiveFinite<float>{12.5f}},
        {.id = EntityId{"spinner"},
         .archetype = EntityArchetype::TubeSpinner,
         .team = Team::White,
         .position = {300000., 0., 0.}},
        {.id = EntityId{"launcher"},
         .archetype = EntityArchetype::MissilePlatform,
         .team = Team::Red,
         .position = {0., 100000., 0.},
         .rotation = {5., 30., 10.}},
    };
    auto const generated_path{ioj::editor::s7_editor_config_path(document)};
    auto const human_source{FString{TEXT(R"scm(; Human-owned source must survive editor export.
(export level-definition)
(define base (module-ref (import-module "Authoring/editor-config.scm") 'scene))
(define level-definition
  (copy-with base
    :settings (merge-settings
      (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
      (level-ref base :settings))
    :entities (append (level-ref base :entities)
      (list (entity :id 'human :archetype 'capital-ship :team 'red
        :position '(600000 0 0) :initial-spawn-delay 60)))
    :logic (logic
      (on :when (entity-destroyed 'capital)
          :do (win 'blue)))))
)scm")}};
    if (!test.TestTrue(
            TEXT("Write initial generated records"),
            write_source(generated_path,
                         ioj::to_fstring(authoring::emit_editor_level_source(*baseline)))) ||
        !test.TestTrue(TEXT("Write composed human root"),
                       write_source(directory.root(), human_source))) {
        return std::nullopt;
    }

    if (!assert_success(test,
                        TEXT("Materialize composed level"),
                        ioj::editor::import_s7_level(level, document))) {
        return std::nullopt;
    }

    auto* const player_binding{binding(document, TEXT("player"))};
    auto* const capital_binding{binding(document, TEXT("capital"))};
    auto* const turret_binding{binding(document, TEXT("turret"))};
    auto* const spinner_binding{binding(document, TEXT("spinner"))};
    auto* const human_binding{binding(document, TEXT("human"))};
    if (!test.TestNotNull(TEXT("Player binding"), player_binding) ||
        !test.TestNotNull(TEXT("Capital binding"), capital_binding) ||
        !test.TestNotNull(TEXT("Turret binding"), turret_binding) ||
        !test.TestNotNull(TEXT("Spinner binding"), spinner_binding) ||
        !test.TestNotNull(TEXT("Human binding"), human_binding)) {
        return std::nullopt;
    }

    auto* const player{CastChecked<ioj::ATestSpaceShip>(player_binding->actor)};
    auto* const capital{Cast<ioj::ATestCapitalShipProxy>(capital_binding->actor)};
    auto* const turret{Cast<ioj::ATestStaticTurretsProxy>(turret_binding->actor)};
    auto* const spinner{Cast<ioj::ATestTubeSpinnerProxy>(spinner_binding->actor)};
    if (!test.TestNotNull(TEXT("Capital proxy"), capital) ||
        !test.TestNotNull(TEXT("Turret proxy"), turret) ||
        !test.TestNotNull(TEXT("Spinner proxy"), spinner) ||
        !test.TestTrue(TEXT("Spinner has multiple fire points"),
                       document.level_config->tube_spinners.fire_point_offsets.Num() > 1)) {
        return std::nullopt;
    }

    test.TestTrue(TEXT("Generated entities are exported"),
                  player->export_to_script && capital->export_to_script &&
                      turret->export_to_script && spinner->export_to_script);
    test.TestFalse(TEXT("Human entity is not exported"),
                   CastChecked<ioj::ATestCapitalShipProxy>(human_binding->actor)->export_to_script);
    player->health_override = 123;
    capital->spawn_time_seconds = 0.1;
    capital->SetActorLocation(FVector{100000.123456789, 42.125, 100.5});
    capital->SetActorRotation(FRotator{10., 20., 30.});
    capital->health = 456;
    capital->initial_spawn_delay = 7.25f;
    capital->spawn_cooldown = 9.5f;
    turret->health = 789;
    turret->laser_damage = 321;
    turret->weapon = ioj::ETurretWeapon::Beam;
    spinner->SetActorRotation(FRotator{0., 45., 0.});
    spinner->initial_fire_point = 1;
    human_binding->actor->SetActorLocation(FVector{700000., 0., 0.});

    if (!assert_success(test,
                        TEXT("Export editor-owned records"),
                        ioj::editor::export_s7_editor_config(level, document))) {
        return std::nullopt;
    }

    auto exported_definition{ioj::editor::read_s7_authored_level(document)};
    if (!assert_success(test, TEXT("Recompose exported level"), exported_definition)) {
        return std::nullopt;
    }

    return FComposedLevelFixture{
        world, &document, generated_path, human_source, std::move(*exported_definition)};
}

}

TEST_CLASS(S7LevelAuthoring, "Sandbox.UnitTests")
{
    TEST_METHOD(ExportComposesWithHumanSourceAndPreservesPrecision)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto fixture{make_composed_fixture(*TestRunner, directory)};
        if (!fixture) {
            return;
        }

        auto& document{*fixture->document};
        auto& level{*fixture->world->GetCurrentLevel()};
        auto const& definition{fixture->definition};
        auto const& generated_path{fixture->generated_path};
        auto const& human_source{fixture->human_source};
        FString saved_root;
        TestRunner->TestTrue(TEXT("Read human source"),
                             FFileHelper::LoadFileToString(saved_root, *directory.root()));
        TestRunner->TestEqual(TEXT("Human source is untouched"), saved_root, human_source);
        auto exported{ioj::editor::read_s7_editor_input(document)};
        if (!assert_success(*TestRunner, TEXT("Read exported data"), exported)) {
            return;
        }
        TestRunner->TestEqual(TEXT("Only the five editor-owned entities are exported"),
                              exported->entities.size(),
                              size_t{5});
        TestRunner->TestEqual(
            TEXT("Human entity appears once"), definition.entities().size(), size_t{6});
        auto const* saved_capital{entity(definition, "capital")};
        auto const* saved_turret{entity(definition, "turret")};
        auto const* saved_spinner{entity(definition, "spinner")};
        auto const* saved_player{entity(definition, "player")};
        auto const* saved_human{entity(definition, "human")};
        auto const* launcher{entity(definition, "launcher")};
        if (!TestRunner->TestTrue(TEXT("Stable authored IDs survive export"),
                                  saved_capital && saved_turret && saved_spinner && saved_player &&
                                      saved_human && launcher)) {
            return;
        }
        auto const* launcher_binding{binding(document, TEXT("launcher"))};
        TestRunner->TestTrue(
            TEXT("Missile platform preserves its proxy, team, and launch transform"),
            launcher_binding && Cast<ioj::AMissilePlatformProxy>(launcher_binding->actor) &&
                launcher->archetype == ioj::levels::EntityArchetype::MissilePlatform &&
                launcher->team == ioj::Team::Red && launcher->position.y() == 100000. &&
                FMath::IsNearlyEqual(launcher->rotation.pitch, 5.) &&
                FMath::IsNearlyEqual(launcher->rotation.yaw, 30.) &&
                FMath::IsNearlyEqual(launcher->rotation.roll, 10.));
        TestRunner->TestTrue(TEXT("Capital transform retains precision"),
                             saved_capital->position.x() == 100000.123456789 &&
                                 saved_capital->position.y() == 42.125 &&
                                 saved_capital->position.z() == 100.5 &&
                                 FMath::IsNearlyEqual(saved_capital->rotation.pitch, 10.) &&
                                 FMath::IsNearlyEqual(saved_capital->rotation.yaw, 20.) &&
                                 FMath::IsNearlyEqual(saved_capital->rotation.roll, 30.));
        TestRunner->TestTrue(
            TEXT("Capital overrides and spawn time survive"),
            saved_capital->spawn_time_seconds.get() == 0.1 && saved_capital->health &&
                saved_capital->health->get().value() == 456 && saved_capital->initial_spawn_delay &&
                saved_capital->initial_spawn_delay->get() == 7.25f &&
                saved_capital->spawn_cooldown && saved_capital->spawn_cooldown->get() == 9.5f);
        TestRunner->TestTrue(
            TEXT("Turret properties and script-authored beam overrides survive export"),
            saved_turret->health && saved_turret->health->get().value() == 789 &&
                saved_turret->laser_damage && saved_turret->laser_damage->get() == 321 &&
                saved_turret->weapon == ioj::sim::TurretWeapon::Beam && saved_turret->beam &&
                saved_turret->beam->damage_per_second &&
                saved_turret->beam->damage_per_second->get() == 7.5f &&
                saved_turret->beam->max_distance &&
                saved_turret->beam->max_distance->get() == 2300.f && saved_turret->beam_radius &&
                saved_turret->beam_radius->get() == 12.5f);
        TestRunner->TestTrue(TEXT("Spinner overrides survive"),
                             saved_spinner->initial_fire_point &&
                                 saved_spinner->initial_fire_point->get() == 1);
        TestRunner->TestTrue(TEXT("Spinner rotation survives"),
                             FMath::IsNearlyEqual(saved_spinner->rotation.yaw, 45.));
        TestRunner->TestTrue(TEXT("Player override survives"),
                             saved_player->health && saved_player->health->get().value() == 123);
        TestRunner->TestTrue(TEXT("Human source controls its entity"),
                             saved_human->position.x() == 600000.);

        binding(document, TEXT("human"))->actor->SetActorLocation(FVector{800000., 0., 0.});
        GEditor->BroadcastEndObjectMovement(*binding(document, TEXT("human"))->actor);
        TestRunner->TestTrue(TEXT("Changes to excluded actors leave the export current"),
                             ioj::editor::s7_scene_needs_export(document) == false);
        auto const written_at{IFileManager::Get().GetTimeStamp(*generated_path)};
        if (!assert_success(*TestRunner,
                            TEXT("Repeat unchanged export"),
                            ioj::editor::export_s7_editor_config(level, document))) {
            return;
        }
        TestRunner->TestEqual(TEXT("Unchanged output is not rewritten"),
                              IFileManager::Get().GetTimeStamp(*generated_path),
                              written_at);
        FString external;
        if (!TestRunner->TestTrue(
                TEXT("Edit the saved scene outside the editor"),
                FFileHelper::LoadFileToString(external, *generated_path) &&
                    write_source(generated_path, external + TEXT("\n; external edit\n")))) {
            return;
        }
        auto const checked{ioj::editor::check_s7_scene(level, document)};
        TestRunner->TestTrue(TEXT("Check Scene reports the file conflict"),
                             !checked && checked.error().Contains(TEXT("Force Export from Scene")));
        TestRunner->TestFalse(TEXT("Normal export preserves the changed file"),
                              ioj::editor::export_s7_editor_config(level, document).has_value());
        if (!assert_success(*TestRunner,
                            TEXT("Force export keeps the scene"),
                            ioj::editor::export_s7_editor_config(
                                level, document, ioj::editor::ExportPolicy::OverwriteSource))) {
            return;
        }
        TestRunner->TestTrue(TEXT("Force export synchronises the source fingerprint"),
                             document.editor_source_matches() && !document.needs_export);
        binding(document, TEXT("capital"))->actor->Destroy();
        TestRunner->TestTrue(TEXT("Deleting an exported actor requires export"),
                             ioj::editor::s7_scene_needs_export(document) == true);
    }

    TEST_METHOD(ImportRestoresExportedProperties)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto fixture{make_composed_fixture(*TestRunner, directory)};
        if (!fixture) {
            return;
        }

        auto& document{*fixture->document};
        auto& level{*fixture->world->GetCurrentLevel()};
        auto* const player_binding{binding(document, TEXT("player"))};
        auto* capital{
            CastChecked<ioj::ATestCapitalShipProxy>(binding(document, TEXT("capital"))->actor)};
        auto* turret{
            CastChecked<ioj::ATestStaticTurretsProxy>(binding(document, TEXT("turret"))->actor)};
        auto* spinner{
            CastChecked<ioj::ATestTubeSpinnerProxy>(binding(document, TEXT("spinner"))->actor)};
        capital->health.Reset();
        capital->initial_spawn_delay.Reset();
        capital->spawn_cooldown.Reset();
        capital->spawn_time_seconds = 0.;
        turret->health.Reset();
        turret->laser_damage.Reset();
        spinner->initial_fire_point.Reset();
        CastChecked<ioj::ATestSpaceShip>(player_binding->actor)->health_override.Reset();
        if (!assert_success(*TestRunner,
                            TEXT("Refresh composed scene"),
                            ioj::editor::import_s7_level(
                                level, document, ioj::editor::RebuildPolicy::DiscardEdits))) {
            return;
        }
        TestRunner->TestFalse(TEXT("Rebuild removed the old proxy"), IsValid(capital));
        capital =
            CastChecked<ioj::ATestCapitalShipProxy>(binding(document, TEXT("capital"))->actor);
        turret =
            CastChecked<ioj::ATestStaticTurretsProxy>(binding(document, TEXT("turret"))->actor);
        spinner =
            CastChecked<ioj::ATestTubeSpinnerProxy>(binding(document, TEXT("spinner"))->actor);
        TestRunner->TestEqual(TEXT("Rebuilt capital uses its team and type folder"),
                              capital->GetFolderPath(),
                              FName{TEXT("Red/CapitalShip")});
        TestRunner->TestEqual(TEXT("Rebuilt turret uses its team and weapon folder"),
                              turret->GetFolderPath(),
                              FName{TEXT("Blue/turret-beam")});
        TestRunner->TestTrue(TEXT("Import restores capital properties on the proxy"),
                             capital->health == 456 && capital->initial_spawn_delay == 7.25f &&
                                 capital->spawn_cooldown == 9.5f &&
                                 capital->spawn_time_seconds == 0.1);
        TestRunner->TestTrue(TEXT("Import restores turret and spinner properties on the proxies"),
                             turret->health == 789 && turret->laser_damage == 321 &&
                                 turret->weapon == ioj::ETurretWeapon::Beam &&
                                 spinner->initial_fire_point == 1);
        turret->show_weapon_reach = true;
        FPropertyChangedEvent range_change{
            FindFProperty<FProperty>(turret->GetClass(), TEXT("show_weapon_reach"))};
        turret->PostEditChangeProperty(range_change);
        auto const* preview{CastChecked<UStaticMeshComponent>(
            turret->GetDefaultSubobjectByName(TEXT("weapon_reach_preview")))};
        TestRunner->TestTrue(TEXT("Imported beam range preview uses the script override"),
                             preview->IsVisibleInEditor() &&
                                 FMath::IsNearlyEqual(preview->Bounds.BoxExtent.X, 2300., 0.1));
        auto const* preview_material{preview->GetMaterial(0)};
        TestRunner->TestTrue(TEXT("The range is visible from inside its sphere"),
                             preview_material && preview_material->IsTwoSided());
        TestRunner->TestTrue(TEXT("Showing the range leaves the scene export current"),
                             ioj::editor::s7_scene_needs_export(document) == false);
        TestRunner->TestTrue(
            TEXT("Import restores the player authoring override"),
            CastChecked<ioj::ATestSpaceShip>(binding(document, TEXT("player"))->actor)
                    ->health_override == 123);

        capital->SetActorLabel(TEXT("CapitalShip_Red"));
        TArray<AActor*> copies;
        GUnrealEd->DuplicateActors({capital}, copies, &level, FVector::ZeroVector);
        TArray<AActor*> second_copy;
        GUnrealEd->DuplicateActors({capital}, second_copy, &level, FVector::ZeroVector);
        copies.Append(second_copy);
        if (!TestRunner->TestEqual(TEXT("Copy two capitals"), copies.Num(), 2)) {
            return;
        }
        for (auto* copy : copies) {
            set_custom_name(*CastChecked<ioj::ATestCapitalShipProxy>(copy), NAME_None);
        }

        auto* fighter{fixture->world->SpawnActor<ioj::ATestFighterProxy>()};
        fighter->set_team(ioj::ETestTeam::Green);
        set_custom_name(*fighter, TEXT("fighter10"));
        TestRunner->TestEqual(TEXT("An explicit generated-looking name is preserved"),
                              fighter->GetActorLabel(),
                              FString{TEXT("fighter10")});
        set_custom_name(*fighter, NAME_None);
        TestRunner->TestEqual(TEXT("Clearing the override restores automatic naming"),
                              fighter->GetActorLabel(),
                              FString{TEXT("fighter-green-0")});
        fighter->SetActorLabel(TEXT("fighter10"));
        if (!assert_success(*TestRunner,
                            TEXT("Bind copies before their team changes"),
                            ioj::editor::export_s7_editor_config(level, document))) {
            return;
        }
        if (!TestRunner->TestTrue(TEXT("Change both copied capitals to magenta through Details"),
                                  edit_team_in_details({copies[0], copies[1]}, TEXT("Magenta")))) {
            return;
        }

        TArray<FString> ids;
        for (auto* copy : copies) {
            TestRunner->TestTrue(TEXT("Each selected capital immediately displays magenta"),
                                 copy->GetActorLabel().StartsWith(TEXT("capitalship-magenta-")));
            ids.Add(copy->GetActorLabel());
        }

        set_custom_name(*capital, TEXT("escort"));
        if (!TestRunner->TestTrue(TEXT("Changing the named capital's team preserves its label"),
                                  edit_team_in_details({capital}, TEXT("Blue")) &&
                                      capital->GetActorLabel() == TEXT("escort"))) {
            return;
        }

        auto const pending{ioj::editor::check_s7_scene(level, document)};
        if (!TestRunner->TestTrue(TEXT("Logic must reference the pending entity name"),
                                  !pending &&
                                      pending.error().Contains(TEXT("Unknown entity: capital"))) ||
            !TestRunner->TestTrue(TEXT("Update the flagship reference"),
                                  write_source(directory.root(),
                                               fixture->human_source.Replace(
                                                   TEXT("entity-destroyed 'capital"),
                                                   *(TEXT("entity-destroyed '") + ids[0]))))) {
            return;
        }
        if (!assert_success(*TestRunner,
                            TEXT("Export changed teams"),
                            ioj::editor::export_s7_editor_config(level, document)) ||
            !assert_success(*TestRunner,
                            TEXT("Rebuild copied capitals and legacy fighter"),
                            ioj::editor::import_s7_level(level, document))) {
            return;
        }

        for (auto const& id : ids) {
            auto* entry{binding(document, id)};
            TestRunner->TestTrue(
                TEXT("Export and rebuild use the Outliner label when Custom Name is None"),
                entry && entry->actor->GetActorLabel() == id);
        }

        auto const* named{binding(document, TEXT("escort"))};
        TestRunner->TestTrue(TEXT("The custom name is the exported ID and survives rebuild"),
                             named && named->actor->GetActorLabel() == TEXT("escort"));
        auto* entry{binding(document, TEXT("fighter10"))};
        TestRunner->TestTrue(TEXT("Rebuilding restores the fighter's exported label"),
                             entry && entry->actor->GetActorLabel() == TEXT("fighter10"));
    }

    TEST_METHOD(RebuildRestoresOwnershipAndExportRejectsDuplicateDeclarations)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto fixture{make_composed_fixture(*TestRunner, directory)};
        if (!fixture) {
            return;
        }

        auto& document{*fixture->document};
        auto& level{*fixture->world->GetCurrentLevel()};
        auto* const human_binding{binding(document, TEXT("human"))};
        auto* const previous_human{CastChecked<ioj::ATestCapitalShipProxy>(human_binding->actor)};
        auto* const unbound{fixture->world->SpawnActor<ioj::ATestStaticTurretsProxy>()};
        unbound->export_to_script = false;
        previous_human->export_to_script = true;
        auto* const pending{fixture->world->SpawnActor<ioj::ATestFighterProxy>()};
        document.set_needs_export(false);
        auto const blocked{ioj::editor::import_s7_level(level, document)};
        TestRunner->TestTrue(
            TEXT("An unbound exportable fighter blocks rebuild even with a clear pending flag"),
            !blocked && blocked.error().Contains(TEXT("unexported scene changes")) &&
                IsValid(pending) && IsValid(previous_human));
        FString baseline;
        FFileHelper::LoadFileToString(baseline, *fixture->generated_path);
        if (!TestRunner->TestTrue(TEXT("Write malformed script"),
                                  write_source(directory.root(), TEXT("(")))) {
            return;
        }
        TestRunner->TestTrue(TEXT("Failed force rebuild preserves the scene"),
                             !ioj::editor::import_s7_level(
                                 level, document, ioj::editor::RebuildPolicy::DiscardEdits) &&
                                 IsValid(pending) && IsValid(previous_human));
        if (!TestRunner->TestTrue(TEXT("Restore saved level"),
                                  write_source(directory.root(), fixture->human_source))) {
            return;
        }

        if (!assert_success(*TestRunner,
                            TEXT("Refresh adopted entity"),
                            ioj::editor::import_s7_level(
                                level, document, ioj::editor::RebuildPolicy::DiscardEdits))) {
            return;
        }

        auto* const replacement{
            CastChecked<ioj::ATestCapitalShipProxy>(binding(document, TEXT("human"))->actor)};
        TestRunner->TestTrue(TEXT("Rebuild keeps unbound actors excluded from export"),
                             IsValid(unbound));
        TestRunner->TestFalse(TEXT("Force rebuild discards pending placements"), IsValid(pending));
        TestRunner->TestFalse(TEXT("Rebuild replaces the bound proxy"), IsValid(previous_human));
        TestRunner->TestFalse(TEXT("Script-owned replacement defaults to excluded"),
                              replacement->export_to_script);
        FString after_rebuild;
        FFileHelper::LoadFileToString(after_rebuild, *fixture->generated_path);
        TestRunner->TestEqual(
            TEXT("Rebuilding preserves the exported file"), after_rebuild, baseline);
        replacement->export_to_script = true;
        TestRunner->TestFalse(TEXT("Check Scene rejects the duplicate ID"),
                              ioj::editor::check_s7_scene(level, document).has_value());
        TestRunner->TestFalse(TEXT("Export rejects the duplicate ID"),
                              ioj::editor::export_s7_editor_config(level, document).has_value());
        TestRunner->TestFalse(TEXT("Force export also rejects the duplicate ID"),
                              ioj::editor::export_s7_editor_config(
                                  level, document, ioj::editor::ExportPolicy::OverwriteSource)
                                  .has_value());
        TestRunner->TestTrue(TEXT("Saved level remains playable"),
                             ioj::editor::read_s7_authored_level(document).has_value());
        GEditor->UndoTransaction();
        TestRunner->TestTrue(TEXT("Undoing a rebuild requests export"), document.needs_export);
        TestRunner->TestTrue(TEXT("Undo restores the discarded placement"), IsValid(pending));
        auto const* restored{binding(document, TEXT("human"))};
        TestRunner->TestTrue(TEXT("Undo restores original proxy and binding"),
                             restored && IsValid(previous_human) &&
                                 restored->actor == previous_human &&
                                 previous_human->export_to_script);
        GEditor->RedoTransaction();
        TestRunner->TestTrue(TEXT("Redo requests export"), document.needs_export);
    }

    TEST_METHOD(ImportEditsTheBaselineWithoutCompoundingHumanTransforms)
    {
        using namespace s7_level_authoring_tests;
        using namespace ioj::levels;
        FTemporarySourceDirectory directory;
        auto* const world{FAutomationEditorCommonUtils::CreateNewMap()};
        auto& level{*world->GetCurrentLevel()};
        auto created{
            ioj::editor::set_up_s7_level(level, ioj::editor::LevelSetup::Create, directory.root())};
        if (!assert_success(*TestRunner, TEXT("Create authoring document"), created)) {
            return;
        }

        auto& document{**created};
        auto baseline{ioj::editor::read_s7_editor_input(document)};
        if (!assert_success(*TestRunner, TEXT("Read baseline"), baseline)) {
            return;
        }
        baseline->title = "Base";
        baseline->player = EntityId{"none"};
        baseline->entities = {{.id = EntityId{"none"},
                               .archetype = EntityArchetype::PlayerFighter,
                               .team = ioj::Team::Blue,
                               .position = {100., 0., 0.}}};
        if (!TestRunner->TestTrue(
                TEXT("Write generated baseline"),
                write_source(ioj::editor::s7_editor_config_path(document),
                             ioj::to_fstring(authoring::emit_editor_level_source(*baseline)))) ||
            !TestRunner->TestTrue(
                TEXT("Write human transformations"),
                write_source(directory.root(), TEXT(R"scm((export level-definition)
(define base (module-ref (import-module "Authoring/editor-config.scm") 'scene))
(define level-definition
  (copy-with base
    :title (string-append (level-ref base :title) " suffix")
    :entities (map (lambda (ship)
      (copy-with ship :position
        (map (lambda (x) (+ x 10)) (entity-ref ship :position))))
      (level-ref base :entities))))
)scm")))) {
            return;
        }

        for (auto iteration{0}; iteration < 2; ++iteration) {
            auto definition{ioj::editor::read_s7_authored_level(document)};
            if (!assert_success(*TestRunner, TEXT("Read composed level"), definition) ||
                !assert_success(*TestRunner,
                                TEXT("Import baseline for editing"),
                                ioj::editor::import_s7_level(level, document))) {
                return;
            }

            auto const* pilot{binding(document, TEXT("none"))};
            if (!TestRunner->TestNotNull(TEXT("The authored symbol none remains a valid binding"),
                                         pilot)) {
                return;
            }
            TestRunner->TestTrue(TEXT("Exported proxy retains baseline coordinates"),
                                 pilot->actor->GetActorLocation() == FVector{100., 0., 0.});
            TestRunner->TestTrue(TEXT("Human title transform executes once"),
                                 definition->metadata().title == "Base suffix");
            TestRunner->TestTrue(TEXT("Human position transform executes once"),
                                 definition->entities().front().position ==
                                     ioj::Vector3d{110., 10., 10.});
            if (!assert_success(*TestRunner,
                                TEXT("Export unchanged baseline"),
                                ioj::editor::export_s7_editor_config(level, document))) {
                return;
            }

            auto saved{ioj::editor::read_s7_editor_input(document)};
            if (!assert_success(*TestRunner, TEXT("Read exported baseline"), saved)) {
                return;
            }
            TestRunner->TestTrue(TEXT("Composed values are never copied into the baseline"),
                                 saved->title == baseline->title &&
                                     saved->entities == baseline->entities);
        }
    }

    TEST_METHOD(MapSaveExportsEditsAndKeepsFailedEditsForRetry)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto fixture{make_composed_fixture(*TestRunner, directory)};
        if (!fixture) {
            return;
        }

        auto* world{fixture->world};
        auto& document{*fixture->document};
        auto* capital{
            CastChecked<ioj::ATestCapitalShipProxy>(binding(document, TEXT("capital"))->actor)};
        auto* root{capital->GetRootComponent()};
        root->SetRelativeLocation(root->GetRelativeLocation() + FVector{20., 0., 0.});
        FPropertyChangedEvent movement{FindFProperty<FProperty>(
            root->GetClass(), USceneComponent::GetRelativeLocationPropertyName())};
        root->PostEditChangeProperty(movement);
        TestRunner->TestTrue(TEXT("Root transform edits request export"), document.needs_export);
        if (!assert_success(
                *TestRunner,
                TEXT("Export moved capital"),
                ioj::editor::export_s7_editor_config(*world->PersistentLevel, document))) {
            return;
        }

        auto* turret{
            CastChecked<ioj::ATestStaticTurretsProxy>(binding(document, TEXT("turret"))->actor)};
        auto const turret_name{turret->GetFName()};
        turret->export_to_script = false;
        FPropertyChangedEvent toggle{FindFProperty<FProperty>(
            turret->GetClass(),
            GET_MEMBER_NAME_CHECKED(ioj::ATestStaticTurretsProxy, export_to_script))};
        turret->PostEditChangeProperty(toggle);
        TestRunner->TestTrue(TEXT("Disabling Export requests export"), document.needs_export);
        auto* extra{world->SpawnActor<ioj::ATestCapitalShipProxy>(
            document.level_config->classes.capital_ship_proxy_class)};
        auto const check_colour{[this, config = document.level_config](
                                    ioj::ATestCapitalShipProxy& actor, ioj::ETestTeam expected) {
            auto const* mesh{actor.FindComponentByClass<UStaticMeshComponent>()};
            auto const& values{mesh->GetCustomPrimitiveData().Data};
            auto const* settings{ioj::editor::scheme_preview_settings(actor.GetWorld())};
            check(settings);
            auto const colour{
                ioj::team_colour(settings->presentation.team_colours, ioj::to_native(expected))};
            TestRunner->TestTrue(
                TEXT("Capital preview uses the shared mesh and team colour"),
                mesh->GetStaticMesh() == config->capital_ships.mesh && values.Num() >= 3 &&
                    FVector3f{values[0], values[1], values[2]}.Equals(FVector3f{colour}));
        }};
        for (auto team : {ioj::ETestTeam::Green, ioj::ETestTeam::Red}) {
            extra->set_team(team);
            FPropertyChangedEvent team_changed{
                FindFProperty<FProperty>(extra->GetClass(), TEXT("team"))};
            extra->PostEditChangeProperty(team_changed);
            check_colour(*extra, team);
        }

        auto* fighter{world->SpawnActor<ioj::ATestFighterProxy>()};
        fighter->set_team(ioj::ETestTeam::Green);
        FPropertyChangedEvent fighter_team{
            FindFProperty<FProperty>(fighter->GetClass(), TEXT("team"))};
        fighter->PostEditChangeProperty(fighter_team);
        set_custom_name(*fighter, TEXT("escort"));
        set_custom_name(*extra, TEXT("outpost"));
        FString previous;
        FFileHelper::LoadFileToString(previous, *fixture->generated_path);
        FObjectSaveContextData autosave;
        autosave.SaveFlags = SAVE_FromAutosave;
        FEditorDelegates::PreSaveWorldWithContext.Broadcast(world, FObjectPreSaveContext{autosave});
        FString saved;
        FFileHelper::LoadFileToString(saved, *fixture->generated_path);
        TestRunner->TestEqual(TEXT("Autosave preserves the exported scene"), saved, previous);
        TestRunner->TestTrue(TEXT("Autosave leaves scene pending"), document.needs_export);

        auto const filename{
            FPaths::Combine(FPaths::ProjectContentDir(),
                            TEXT("S7SaveTest") + FGuid::NewGuid().ToString() + TEXT(".umap"))};
        ON_SCOPE_EXIT {
            FAutomationEditorCommonUtils::CreateNewMap();
            IFileManager::Get().Delete(*filename);
        };
        if (!TestRunner->TestTrue(TEXT("Save editable map"),
                                  FEditorFileUtils::SaveMap(world, filename))) {
            return;
        }
        TestRunner->TestFalse(TEXT("Map save exports edits"), document.needs_export);
        FFileHelper::LoadFileToString(saved, *fixture->generated_path);
        TestRunner->TestTrue(TEXT("Map save publishes the new actor"),
                             saved.Contains(TEXT("outpost")));
        FAutomationEditorCommonUtils::CreateNewMap();
        if (!TestRunner->TestTrue(TEXT("Reopen map"), FEditorFileUtils::LoadMap(filename))) {
            return;
        }
        world = GEditor->GetEditorWorldContext().World();
        auto reopened{ioj::editor::find_level_authoring_document(*world->PersistentLevel)};
        if (!reopened || !TestRunner->TestNotNull(TEXT("Saved document"), *reopened)) {
            return;
        }

        auto const* saved_player{binding(**reopened, TEXT("player"))};
        auto const* saved_capital{binding(**reopened, TEXT("capital"))};
        auto const* saved_spinner{binding(**reopened, TEXT("spinner"))};
        if (!TestRunner->TestTrue(TEXT("Reopened map has its authored bindings"),
                                  saved_player && saved_capital && saved_spinner)) {
            return;
        }

        auto const* player_proxy{Cast<ioj::ATestSpaceShip>(saved_player->actor)};
        auto const* capital_proxy{Cast<ioj::ATestCapitalShipProxy>(saved_capital->actor)};
        auto const* spinner_proxy{Cast<ioj::ATestTubeSpinnerProxy>(saved_spinner->actor)};
        auto const* turret_proxy{
            FindObjectFast<ioj::ATestStaticTurretsProxy>(world->PersistentLevel, turret_name)};
        TestRunner->TestTrue(TEXT("Player team and health survive save"),
                             player_proxy && player_proxy->get_team() == ioj::ETestTeam::Blue &&
                                 player_proxy->health_override == 123);
        TestRunner->TestTrue(TEXT("Capital spawn timing and health survive save"),
                             capital_proxy && capital_proxy->get_team() == ioj::ETestTeam::Red &&
                                 capital_proxy->spawn_time_seconds == 0.1 &&
                                 capital_proxy->health == 456 &&
                                 capital_proxy->initial_spawn_delay == 7.25f &&
                                 capital_proxy->spawn_cooldown == 9.5f);
        TestRunner->TestTrue(TEXT("Spinner fire point survives save"),
                             spinner_proxy && spinner_proxy->initial_fire_point == 1);
        TestRunner->TestTrue(TEXT("Excluded turret and its overrides survive save"),
                             turret_proxy && !turret_proxy->export_to_script &&
                                 turret_proxy->health == 789 && turret_proxy->laser_damage == 321);

        auto* bound{binding(**reopened, TEXT("outpost"))};
        if (!TestRunner->TestTrue(TEXT("Binding survives reopen"),
                                  bound && IsValid(bound->actor))) {
            return;
        }

        check_colour(*CastChecked<ioj::ATestCapitalShipProxy>(bound->actor), ioj::ETestTeam::Red);
        auto const* escort{binding(**reopened, TEXT("escort"))};
        if (!TestRunner->TestTrue(TEXT("Saved fighter binding survives reopen"),
                                  escort && IsValid(escort->actor))) {
            return;
        }

        auto const* preview{
            CastChecked<UInstancedStaticMeshComponent>(escort->actor->GetRootComponent())};
        auto const& rgb{preview->PerInstanceSMCustomData};
        auto const* settings{ioj::editor::scheme_preview_settings(escort->actor->GetWorld())};
        check(settings);
        auto const green{ioj::team_colour(settings->presentation.team_colours, ioj::Team::Green)};
        TestRunner->TestTrue(
            TEXT("Reopening restores one fighter instance with its saved colour and label"),
            preview->GetInstanceCount() == 1 && rgb.Num() == 3 &&
                FVector3f{rgb[0], rgb[1], rgb[2]}.Equals(FVector3f{green}) &&
                escort->actor->GetActorLabel() == TEXT("escort"));
        TestRunner->TestFalse(TEXT("Reopening keeps the export current"),
                              (*reopened)->needs_export);

        auto* const package{world->GetOutermost()};
        package->SetDirtyFlag(false);
        CastChecked<ioj::ATestCapitalShipProxy>(bound->actor)->health = 321;
        if (!assert_success(
                *TestRunner,
                TEXT("Explicitly export a changed value from a clean map"),
                ioj::editor::export_s7_editor_config(*world->PersistentLevel, **reopened))) {
            return;
        }
        TestRunner->TestTrue(TEXT("A new source fingerprint marks the map for saving"),
                             package->IsDirty());
        FFileHelper::LoadFileToString(saved, *fixture->generated_path);

        auto* duplicate{world->SpawnActor<ioj::ATestStaticTurretsProxy>()};
        set_custom_name(*duplicate, TEXT("outpost"));
        TestRunner->AddExpectedMessage(TEXT("Scene export failed: Invalid or duplicate entity ID"),
                                       ELogVerbosity::Warning,
                                       EAutomationExpectedMessageFlags::Contains,
                                       1);
        TestRunner->TestTrue(TEXT("Failed export still saves map"),
                             FEditorFileUtils::SaveMap(world, filename));
        TestRunner->TestTrue(TEXT("Failed export remains pending"), (*reopened)->needs_export);
        FString after_failure;
        FFileHelper::LoadFileToString(after_failure, *fixture->generated_path);
        TestRunner->TestEqual(TEXT("Failed export keeps previous file"), after_failure, saved);
        FAutomationEditorCommonUtils::CreateNewMap();
        if (TestRunner->TestTrue(TEXT("Reopen failed export"),
                                 FEditorFileUtils::LoadMap(filename))) {
            world = GEditor->GetEditorWorldContext().World();
            auto& level{*world->PersistentLevel};
            auto loaded{ioj::editor::find_level_authoring_document(level)};
            if (!TestRunner->TestTrue(TEXT("Reopen retains pending edits"),
                                      loaded && *loaded && (*loaded)->needs_export)) {
                return;
            }

            auto* const outpost{binding(**loaded, TEXT("outpost"))->actor.Get()};
            ioj::editor::unlink_s7_level(**loaded);
            TestRunner->TestTrue(TEXT("Unlink keeps the placed outpost"), IsValid(outpost));
            TestRunner->TestFalse(TEXT("Detached map cannot launch its former script"),
                                  ioj::editor::prepare_staged_level(**loaded).has_value());
            if (!TestRunner->TestTrue(TEXT("Save the detached map"),
                                      FEditorFileUtils::SaveMap(world, filename))) {
                return;
            }
            FString after_unlink;
            TestRunner->TestTrue(
                TEXT("Saving after unlink preserves the old scene file"),
                FFileHelper::LoadFileToString(after_unlink, *fixture->generated_path) &&
                    after_unlink == saved);
            FAutomationEditorCommonUtils::CreateNewMap();
            if (!TestRunner->TestTrue(TEXT("Reopen the detached map"),
                                      FEditorFileUtils::LoadMap(filename))) {
                return;
            }
            auto& detached{*GEditor->GetEditorWorldContext().World()->PersistentLevel};
            auto link{ioj::editor::find_linked_level_document(detached)};
            TestRunner->TestTrue(TEXT("The saved map stays unlinked"), link && !*link);
            FTemporarySourceDirectory new_script;
            auto created{ioj::editor::set_up_s7_level(
                detached, ioj::editor::LevelSetup::Create, new_script.root())};
            TestRunner->TestTrue(TEXT("Create attaches a new script to the existing placements"),
                                 created && binding(**created, TEXT("outpost")));
        }
    }

    TEST_METHOD(NewProxiesExportThroughTheGeneratedEntryPoint)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto* const world{FAutomationEditorCommonUtils::CreateNewMap()};
        auto& level{*world->GetCurrentLevel()};
        auto created{
            ioj::editor::set_up_s7_level(level, ioj::editor::LevelSetup::Create, directory.root())};
        if (!assert_success(*TestRunner, TEXT("Create authoring files"), created)) {
            return;
        }

        auto& document{**created};
        auto* const player{world->SpawnActor<ioj::ATestSpaceShip>(
            document.level_config->classes.player_ship_class.Get(), FTransform::Identity)};
        if (!TestRunner->TestNotNull(TEXT("New player proxy"), player)) {
            return;
        }
        TestRunner->TestTrue(TEXT("An unbound player requires export"),
                             ioj::editor::s7_scene_needs_export(document) == true);
        player->export_to_script = false;
        TestRunner->TestTrue(TEXT("Changes remain pending until export"),
                             ioj::editor::s7_scene_needs_export(document) == true);
        player->export_to_script = true;
        auto* const ignored{world->SpawnActor<ioj::ATestStaticTurretsProxy>()};
        auto set_weapon = [&](ioj::ETurretWeapon weapon) {
            ignored->weapon = weapon;
            FPropertyChangedEvent change{
                FindFProperty<FProperty>(ignored->GetClass(), TEXT("weapon"))};
            ignored->PostEditChangeProperty(change);
        };
        TestRunner->TestEqual(TEXT("New projectile turret label"),
                              ignored->GetActorLabel(),
                              FString{TEXT("turret-laser-white-0")});
        set_weapon(ioj::ETurretWeapon::Beam);
        TestRunner->TestEqual(TEXT("Switching to beam updates the turret label"),
                              ignored->GetActorLabel(),
                              FString{TEXT("turret-beam-white-0")});
        set_weapon(ioj::ETurretWeapon::Projectile);
        TestRunner->TestEqual(TEXT("Switching back restores the projectile label"),
                              ignored->GetActorLabel(),
                              FString{TEXT("turret-laser-white-0")});
        ignored->export_to_script = false;
        bool const was_editor_only{ignored->bIsEditorOnlyActor != 0};
        document.camera.targets.Add(ignored);
        struct PowerNodePlacement {
            UClass* actor_class;
            std::string_view id;
            ioj::EPowerNodeMode mode;
            ioj::ETestTeam team;
            FVector position;
        };
        std::array const power_nodes{
            PowerNodePlacement{ioj::APowerGeneratorProxy::StaticClass(),
                               "north-generator",
                               ioj::EPowerNodeMode::Generator,
                               ioj::ETestTeam::Blue,
                               {-50000., 20000., 0.}},
            PowerNodePlacement{ioj::APowerRelayProxy::StaticClass(),
                               "south-relay",
                               ioj::EPowerNodeMode::Relay,
                               ioj::ETestTeam::Red,
                               {50000., -20000., 0.}},
        };
        TestRunner->TestTrue(
            TEXT("The legacy power node is hidden from placement"),
            ioj::APowerNodeProxy::StaticClass()->HasAnyClassFlags(CLASS_NotPlaceable));
        for (auto const& node : power_nodes) {
            auto const id{ioj::to_fstring(node.id)};
            TestRunner->TestFalse(
                id + TEXT(" has placement restrictions"),
                node.actor_class->HasAnyClassFlags(CLASS_NotPlaceable | CLASS_Abstract));
            auto* const proxy{world->SpawnActor<ioj::APowerProxyBase>(
                node.actor_class, node.position, FRotator::ZeroRotator)};
            if (!TestRunner->TestNotNull(id + TEXT(" spawns in the editor world"), proxy)) {
                return;
            }
            TestRunner->TestTrue(id + TEXT(" spawns with its fixed role"),
                                 proxy->node_mode() == node.mode);
            proxy->set_team(node.team);
            set_custom_name(*proxy, FName{*id});
        }

        FVector const wing_position{5000, 1500, 1000};
        FRotator const wing_rotation{25, 70, 30};
        auto* wing{world->SpawnActor<ioj::ATestFighterProxy>(wing_position, wing_rotation)};
        TestRunner->TestTrue(TEXT("Placed fighter has its team label"),
                             wing->GetActorLabel().StartsWith(TEXT("fighter-white-")));
        {
            FScopedTransaction transaction{FText::FromString(TEXT("Edit fighter team"))};
            wing->Modify();
            wing->set_team(ioj::ETestTeam::Red);
            FPropertyChangedEvent team_change{
                FindFProperty<FProperty>(wing->GetClass(), TEXT("team"))};
            wing->PostEditChangeProperty(team_change);
        }
        GEditor->UndoTransaction();
        TestRunner->TestTrue(TEXT("Undo restores the fighter team and label"),
                             wing->get_team() == ioj::ETestTeam::White &&
                                 wing->GetActorLabel().StartsWith(TEXT("fighter-white-")));
        GEditor->RedoTransaction();
        TestRunner->TestTrue(TEXT("Changing the team refreshes the fighter label"),
                             wing->GetActorLabel().StartsWith(TEXT("fighter-red-")));
        TArray<AActor*> copies;
        GUnrealEd->DuplicateActors({wing}, copies, &level, FVector::ZeroVector);
        if (!TestRunner->TestEqual(TEXT("Duplicate the red fighter"), copies.Num(), 1)) {
            return;
        }
        TestRunner->TestTrue(TEXT("Duplicate fighter gets a unique team label"),
                             copies[0]->GetActorLabel().StartsWith(TEXT("fighter-red-")) &&
                                 copies[0]->GetActorLabel() != wing->GetActorLabel());
        world->EditorDestroyActor(copies[0], true);
        set_custom_name(*wing, TEXT("wing"));
        wing->PostEditMove(true);
        TestRunner->TestEqual(TEXT("Moving a fighter keeps its authored label"),
                              wing->GetActorLabel(),
                              FString{TEXT("wing")});
        auto* mesh{CastChecked<UInstancedStaticMeshComponent>(wing->GetRootComponent())};
        auto const* settings{ioj::editor::scheme_preview_settings(wing->GetWorld())};
        check(settings);
        auto const colour{ioj::team_colour(settings->presentation.team_colours, ioj::Team::Red)};
        auto const& rgb{mesh->PerInstanceSMCustomData};
        TestRunner->TestTrue(TEXT("Fighter preview supplies the runtime material its team RGB"),
                             mesh->GetInstanceCount() == 1 && rgb.Num() == 3 &&
                                 FVector3f{rgb[0], rgb[1], rgb[2]}.Equals(FVector3f{colour}));
        TestRunner->TestTrue(TEXT("Placed fighter previews the runtime mesh"),
                             mesh->GetStaticMesh() &&
                                 mesh->GetStaticMesh() ==
                                     document.level_config->fighters.mesh.Get());
        player->SetActorLabel(TEXT("pilot"));
        player->set_team(ioj::ETestTeam::Blue);
        if (!assert_success(*TestRunner,
                            TEXT("Check unbound actor"),
                            ioj::editor::check_s7_scene(level, document))) {
            return;
        }
        TestRunner->TestTrue(TEXT("Checking leaves edits pending"), document.needs_export);
        TestRunner->TestTrue(TEXT("Checking leaves actors unbound"), document.entities.IsEmpty());
        auto untouched{ioj::editor::read_s7_editor_input(document)};
        TestRunner->TestTrue(TEXT("Checking preserves baseline"),
                             untouched && untouched->entities.empty());
        if (!assert_success(*TestRunner,
                            TEXT("Export adopts newly created proxy"),
                            ioj::editor::export_s7_editor_config(level, document))) {
            return;
        }

        auto& modes{GLevelEditorModeTools()};
        auto const had_mode{modes.IsModeActive(US7LevelAuthoringMode::mode_id)};
        modes.ActivateMode(US7LevelAuthoringMode::mode_id);
        ON_SCOPE_EXIT {
            if (!had_mode) {
                modes.DeactivateMode(US7LevelAuthoringMode::mode_id);
            }
        };
        auto& mode{*CastChecked<US7LevelAuthoringMode>(
            modes.GetActiveScriptableMode(US7LevelAuthoringMode::mode_id))};
        GEditor->SelectNone(false, true);
        GEditor->SelectActor(player, true, true);
        TestRunner->TestEqual(TEXT("Selected player shows its bound ID"),
                              mode.selected_script_id(),
                              FString{TEXT("pilot")});
        mode.rename_selected_entity(TEXT("wing"));
        TestRunner->TestEqual(TEXT("Duplicate ID keeps the binding"),
                              mode.selected_script_id(),
                              FString{TEXT("pilot")});
        {
            TGuardValue<bool> unattended{GIsRunningUnattendedScript, true};
            mode.force_rebuild_scene();
        }
        TestRunner->TestTrue(TEXT("Declining force rebuild keeps the selected actor and bindings"),
                             IsValid(player) && mode.selected_script_id() == TEXT("pilot"));
        mode.rename_selected_entity(TEXT("lead"));
        TestRunner->TestEqual(
            TEXT("Renaming updates the binding"), mode.selected_script_id(), FString{TEXT("lead")});
        GEditor->UndoTransaction();
        TestRunner->TestEqual(
            TEXT("Undo restores the script ID"), mode.selected_script_id(), FString{TEXT("pilot")});
        GEditor->SelectActor(wing, true, true);
        TestRunner->TestTrue(TEXT("Multiple selection hides the ID"),
                             mode.selected_script_id().IsEmpty());
        GEditor->SelectNone(false, true);
        GEditor->SelectActor(ignored, true, true);
        TestRunner->TestTrue(TEXT("Unbound selection hides the ID"),
                             mode.selected_script_id().IsEmpty());

        auto const* adopted{binding(document, TEXT("pilot"))};
        TestRunner->TestTrue(TEXT("New proxy defaults to Export"),
                             adopted && adopted->actor == player && player->export_to_script);
        TestRunner->TestEqual(
            TEXT("The pilot, fighter, generator and relay are bound"), document.entities.Num(), 4);
        TestRunner->TestEqual(TEXT("Export preserves the target actor flags"),
                              ignored->bIsEditorOnlyActor != 0,
                              was_editor_only);
        auto definition{ioj::editor::read_s7_authored_level(document)};
        if (!assert_success(
                *TestRunner, TEXT("Generated root includes its own configuration"), definition)) {
            return;
        }
        TestRunner->TestEqual(TEXT("New roots inherit the shared base"),
                              definition->settings().tick.tick_rate.hz(),
                              75.);
        TestRunner->TestTrue(TEXT("Entry point resolves the adopted player"),
                             definition->player_entity_id() == ioj::levels::EntityId{"pilot"});

        auto compiled{
            ioj::editor::validate_playable_s7_definition(*definition, *document.level_config)};
        if (!assert_success(*TestRunner, TEXT("Compile carrier-free level"), compiled)) {
            return;
        }

        auto const& exported_wing{definition->entity(ioj::levels::EntityId{"wing"})};
        TestRunner->TestTrue(TEXT("Export resolves the placed red fighter"),
                             exported_wing.archetype == ioj::levels::EntityArchetype::Fighter &&
                                 exported_wing.team == ioj::Team::Red);
        TestRunner->TestTrue(TEXT("Export drops fighter roll"), exported_wing.rotation.roll == 0.0);
        for (auto const& node : power_nodes) {
            auto const id{ioj::to_fstring(node.id)};
            auto const* saved{entity(*definition, node.id)};
            if (!TestRunner->TestNotNull(id + TEXT(" is exported with its script ID"), saved)) {
                return;
            }
            auto const role{node.mode == ioj::EPowerNodeMode::Generator
                                ? ioj::sim::PowerNodeMode::Generator
                                : ioj::sim::PowerNodeMode::Relay};
            TestRunner->TestTrue(id + TEXT(" exports its power-node role and team"),
                                 saved->archetype == ioj::levels::EntityArchetype::PowerNode &&
                                     saved->power_node_mode == role &&
                                     saved->team == ioj::to_native(node.team));
        }

        FString standalone;
        if (!TestRunner->TestTrue(TEXT("Read exported scene"),
                                  FFileHelper::LoadFileToString(
                                      standalone, *ioj::editor::s7_editor_config_path(document))) ||
            !TestRunner->TestTrue(
                TEXT("Make the level standalone"),
                write_source(
                    directory.root(),
                    standalone +
                        TEXT("\n(export level-definition)\n(define level-definition scene)\n")))) {
            return;
        }
        player->SetActorLocation(FVector{100, 20, 30});
        GEditor->BroadcastEndObjectMovement(*player);
        TestRunner->TestTrue(TEXT("Standalone levels do not import the editor config"),
                             ioj::editor::s7_scene_needs_export(document) == false);
        TestRunner->TestFalse(TEXT("Play stops when the level dropped the edited scene"),
                              ioj::editor::prepare_staged_level(document).has_value());
        TestRunner->TestFalse(TEXT("A standalone level cannot export its orphaned config"),
                              ioj::editor::check_s7_scene(level, document).has_value());
        if (!assert_success(*TestRunner,
                            TEXT("Rebuild standalone level"),
                            ioj::editor::import_s7_level(
                                level, document, ioj::editor::RebuildPolicy::DiscardEdits))) {
            return;
        }

        for (auto const& node : power_nodes) {
            auto const id{ioj::to_fstring(node.id)};
            auto const* restored_binding{binding(document, id)};
            auto const* proxy{restored_binding ? Cast<ioj::APowerProxyBase>(restored_binding->actor)
                                               : nullptr};
            if (!TestRunner->TestNotNull(id + TEXT(" is rebound to a power node"), proxy)) {
                return;
            }
            TestRunner->TestTrue(id + TEXT(" rebuilds with its concrete class and role"),
                                 proxy->GetClass() == node.actor_class &&
                                     proxy->node_mode() == node.mode);
            TestRunner->TestTrue(id + TEXT(" rebuilds with its team"),
                                 proxy->get_team() == node.team);
        }

        auto const* wing_binding{binding(document, TEXT("wing"))};
        if (!TestRunner->TestNotNull(TEXT("Authored fighter ID survives rebuild"), wing_binding)) {
            return;
        }

        auto* restored{CastChecked<ioj::ATestFighterProxy>(wing_binding->actor)};
        TestRunner->TestEqual(TEXT("Imported fighter uses the script ID as its label"),
                              restored->GetActorLabel(),
                              FString{TEXT("wing")});
        TestRunner->TestTrue(TEXT("Rebuilt fighter retains its placement and team"),
                             restored->GetActorLocation().Equals(wing_position) &&
                                 restored->GetActorForwardVector().Equals(wing_rotation.Vector()) &&
                                 restored->get_team() == ioj::ETestTeam::Red);
        auto const* standalone_pilot{binding(document, TEXT("pilot"))};
        TestRunner->TestTrue(
            TEXT("Standalone level owns its pilot"),
            standalone_pilot &&
                !CastChecked<ioj::ATestSpaceShip>(standalone_pilot->actor)->export_to_script);
    }

    TEST_METHOD(CreatingAuthoringFilesPreservesExistingHumanSource)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto const source{FString{TEXT(R"scm(; Keep my source
(level :title "Human")
)scm")}};
        if (!TestRunner->TestTrue(TEXT("Write existing human file"),
                                  write_source(directory.root(), source))) {
            return;
        }

        auto* const world{FAutomationEditorCommonUtils::CreateNewMap()};
        auto created{ioj::editor::set_up_s7_level(
            *world->GetCurrentLevel(), ioj::editor::LevelSetup::Link, directory.root())};
        TestRunner->TestFalse(TEXT("Reject invalid level"), created.has_value());
        FString saved;
        TestRunner->TestTrue(TEXT("Read preserved file"),
                             FFileHelper::LoadFileToString(saved, *directory.root()));
        TestRunner->TestEqual(TEXT("Existing human source is never replaced"), saved, source);
        TestRunner->TestFalse(TEXT("Invalid links create no baseline"),
                              FPaths::FileExists(FPaths::Combine(
                                  directory.path, TEXT("Authoring/editor-config.scm"))));
    }

    TEST_METHOD(CheckSceneReportsPlacementScriptAndAssetIssues)
    {
        using namespace s7_level_authoring_tests;
        FTemporarySourceDirectory directory;
        auto fixture{make_composed_fixture(*TestRunner, directory)};
        if (!fixture) {
            return;
        }

        auto& document{*fixture->document};
        auto& level{*fixture->world->GetCurrentLevel()};
        auto* const shared{document.level_config.Get()};
        auto* const assets{DuplicateObject(shared, &document)};
        document.level_config = assets;
        auto* const producer{NewObject<UStaticMesh>(assets)};
        auto* const obsolete_socket{NewObject<UStaticMeshSocket>(producer)};
        obsolete_socket->SocketName = TEXT("Power");
        producer->AddSocket(obsolete_socket);
        assets->world_meshes.producer = producer;
        for (auto const* names : {TEXT("PowerIn"), TEXT("Dock")}) {
            TestRunner->AddExpectedMessage(
                FString::Printf(TEXT("Resource producer mesh %s is missing socket %s."),
                                *producer->GetPathName(),
                                names),
                ELogVerbosity::Warning,
                EAutomationExpectedMessageFlags::Contains,
                1,
                false);
        }
        TestRunner->TestTrue(
            TEXT("Missing mesh sockets warn and still allow the scene check to pass"),
            ioj::editor::check_s7_scene(level, document).has_value());
        assets->world_meshes.producer = shared->world_meshes.producer;
        assets->capital_ships.mesh = nullptr;
        auto const errors{ioj::editor::check_s7_scene(level, document)};
        TestRunner->TestTrue(TEXT("Missing required mesh fails validation"),
                             !errors && errors.error().Contains(TEXT("capital_ships.mesh")));
        document.level_config = nullptr;
        auto const missing{ioj::editor::check_s7_scene(level, document)};
        TestRunner->TestTrue(TEXT("Missing shared resource asset is diagnosed"),
                             !missing && missing.error().Contains(TEXT("Shared level asset")));

        document.level_config = shared;
        auto* const capital{binding(document, TEXT("capital"))->actor.Get()};
        auto const location{capital->GetActorLocation()};
        capital->SetActorLocation(FVector{1.e8, 0., 0.});
        auto const placement{ioj::editor::check_s7_scene(level, document)};
        TestRunner->TestTrue(TEXT("Check sees an unexported out-of-grid placement"),
                             !placement &&
                                 placement.error().Contains(TEXT("outside the collision grid")));
        capital->SetActorLocation(location);

        document.level_config = assets;
        assets->capital_ships.mesh = shared->capital_ships.mesh;
        assets->repair_craft.mesh = nullptr;
        auto* const repair{fixture->world->SpawnActor<ioj::ARepairCraftProxy>()};
        repair->set_team(ioj::ETestTeam::Red);
        repair->spawn_time_seconds = 3.5;
        set_custom_name(*repair, TEXT("medic"));
        auto const missing_repair{ioj::editor::check_s7_scene(level, document)};
        TestRunner->TestTrue(TEXT("A placed repair craft identifies its missing mesh slot"),
                             !missing_repair &&
                                 missing_repair.error().Contains(TEXT("Repair Craft > Mesh")));

        assets->repair_craft.mesh = shared->fighters.mesh;
        if (!assert_success(*TestRunner,
                            TEXT("Export the placed repair craft"),
                            ioj::editor::export_s7_editor_config(level, document)) ||
            !assert_success(*TestRunner,
                            TEXT("Reimport the repair craft"),
                            ioj::editor::import_s7_level(level, document))) {
            return;
        }
        auto* const medic{binding(document, TEXT("medic"))};
        auto* const restored{medic ? Cast<ioj::ARepairCraftProxy>(medic->actor) : nullptr};
        TestRunner->TestTrue(TEXT("Repair craft name, class, team and spawn time round trip"),
                             restored && restored->get_team() == ioj::ETestTeam::Red &&
                                 restored->spawn_time_seconds == 3.5);

        if (!TestRunner->TestTrue(TEXT("Remove entry point"),
                                  IFileManager::Get().Delete(*directory.root()))) {
            return;
        }
        TestRunner->TestTrue(TEXT("Validate reports the missing root"),
                             !ioj::editor::check_s7_scene(level, document).has_value());
        if (!TestRunner->TestTrue(TEXT("Write malformed root"),
                                  write_source(directory.root(), TEXT("(level")))) {
            return;
        }
        TestRunner->TestTrue(TEXT("Validate reports the malformed root"),
                             !ioj::editor::check_s7_scene(level, document).has_value());
    }
};
