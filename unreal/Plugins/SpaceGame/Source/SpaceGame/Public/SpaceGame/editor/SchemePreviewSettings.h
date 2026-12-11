#pragma once

#if WITH_EDITOR
#include <ioj/settings/settings.h>

#include <Delegates/Delegate.h>

class UWorld;

namespace ioj::editor {
DECLARE_DELEGATE_RetVal_OneParam(settings::Settings const*, FSchemePreviewSettingsQuery, UWorld&);

SPACEGAME_API auto scheme_preview_settings_query() -> FSchemePreviewSettingsQuery&;
SPACEGAME_API auto scheme_preview_settings(UWorld* world) -> settings::Settings const*;
}
#endif
