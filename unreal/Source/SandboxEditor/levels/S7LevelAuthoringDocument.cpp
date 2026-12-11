#include "SandboxEditor/levels/S7LevelAuthoringDocument.h"

#include "SandboxEditor/levels/S7LevelAuthoringSession.h"
#include "SandboxEditor/logging/SandboxEditorLogCategories.h"

#include "Misc/SecureHash.h"
#include <UObject/Package.h>

AS7LevelAuthoringDocument::AS7LevelAuthoringDocument() {
    SetActorHiddenInGame(true);
    SetCanBeDamaged(false);
}

void AS7LevelAuthoringDocument::set_needs_export(bool value) {
    value = value && !source_path.IsEmpty();
    if (needs_export != value) {
        needs_export = value;
        MarkPackageDirty();
    }
}

void AS7LevelAuthoringDocument::PostLoad() {
    Super::PostLoad();
    if (!source_path.IsEmpty() && editor_source_hash.IsEmpty() && !needs_export) {
        remember_editor_source();
    }
}
void AS7LevelAuthoringDocument::PostDuplicate(EDuplicateMode::Type duplicate_mode) {
    Super::PostDuplicate(duplicate_mode);
    if (duplicate_mode != EDuplicateMode::World || source_path.IsEmpty()) {
        return;
    }

    auto const result{ioj::editor::copy_s7_level_script(*this)};
    if (!result) {
        UE_LOG(LogS7LevelAuthoring,
               Error,
               TEXT("Could not copy %s for %s: %s. The copy is unlinked."),
               *source_path,
               *GetOutermost()->GetName(),
               *result.error());
        clear_script_link();
    }
}
void AS7LevelAuthoringDocument::clear_script_link() {
    source_path.Reset();
    editor_source_hash.Reset();
    set_needs_export(false);
    MarkPackageDirty();
}
bool AS7LevelAuthoringDocument::remember_editor_source() {
    auto hash{LexToString(FMD5Hash::HashFile(*ioj::editor::s7_editor_config_path(*this)))};
    if (editor_source_hash == hash) {
        return false;
    }

    editor_source_hash = MoveTemp(hash);
    return true;
}
bool AS7LevelAuthoringDocument::editor_source_matches() const {
    auto const hash{FMD5Hash::HashFile(*ioj::editor::s7_editor_config_path(*this))};
    return hash.IsValid() && LexToString(hash) == editor_source_hash;
}
