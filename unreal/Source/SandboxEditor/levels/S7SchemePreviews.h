#pragma once

#include <ioj/settings/settings.h>

class UWorld;

namespace ioj::editor {
void register_scheme_previews();
void unregister_scheme_previews();
bool refresh_scheme_previews(UWorld& world);
void on_scheme_preview_map_opened(UWorld& world);
void cache_scheme_preview_settings(UWorld& world, settings::Settings const& settings);
}
