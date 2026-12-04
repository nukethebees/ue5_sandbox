#include "SpaceGame/editor/SchemePreviewSettings.h"

#if WITH_EDITOR
#include <Engine/World.h>

namespace ioj::editor {
auto scheme_preview_settings_query() -> FSchemePreviewSettingsQuery& {
    static FSchemePreviewSettingsQuery query;
    return query;
}

auto scheme_preview_settings(UWorld* world) -> settings::Settings const* {
    auto& query{scheme_preview_settings_query()};
    return world && world->WorldType == EWorldType::Editor && query.IsBound() ? query.Execute(*world)
                                                                              : nullptr;
}
}
#endif
