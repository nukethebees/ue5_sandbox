#include <ioj/levels/authoring/settings_parser.h>

#include "reader_diagnostics.h"
#include <ioj/levels/authoring/input_readers.h>
#include <ioj/levels/configuration_validation.h>

#include <expected>
#include <utility>

namespace ioj::levels::authoring {
auto parse_settings(s7::Ast const& ast, s7::NodeIndex root) -> SettingsReadResult {
    auto settings{s7::read<settings::Settings>(ast, root, "").transform_error(detail::diagnostics)};
    if (!settings) {
        return settings;
    }

    Diagnostics diagnostics;
    validate_configuration(*settings, "", diagnostics);
    if (!diagnostics.errors.empty()) {
        return std::unexpected{std::move(diagnostics)};
    }

    return settings;
}
}
