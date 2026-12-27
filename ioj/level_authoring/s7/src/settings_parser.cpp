#include <ioj/levels/authoring/settings_parser.h>

#include "reader_diagnostics.h"
#include <ioj/levels/authoring/input_readers.h>

namespace ioj::levels::authoring {
auto parse_settings(s7::Ast const& ast, s7::NodeIndex root) -> SettingsReadResult {
    return s7::read<settings::Settings>(ast, root, "").transform_error(detail::diagnostics);
}
}
