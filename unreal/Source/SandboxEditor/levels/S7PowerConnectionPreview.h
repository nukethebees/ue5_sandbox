#pragma once

class UWorld;

namespace ioj::editor {
void register_power_connection_preview();
void unregister_power_connection_preview();
void reload_power_connection_preview(UWorld& world);
}
