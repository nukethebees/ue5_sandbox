#include <lispb/schema/declarations/module_settings_store.h>

#include "schema_columns.h"

#include <cassert>
#include <filesystem>

namespace lispb {

auto module_include_path(std::string_view const header) -> std::string {
    std::filesystem::path const file{header};
    auto const path{file.generic_string()};
    constexpr std::string_view prefix{"include/"};

    if (path.starts_with(prefix)) {
        return path.substr(prefix.size());
    }

    if (auto const root{path.rfind("/include/")}; root != std::string::npos) {
        return path.substr(root + 1 + prefix.size());
    }

    return file.filename().generic_string();
}

auto ModuleSettingsStore::append() -> ModuleSettingsId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(
        name, header, source, namespace_name, prelude_lines, epilogue_lines);

    return ModuleSettingsId{index + 1};
}

}
