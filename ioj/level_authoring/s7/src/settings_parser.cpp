#include <ioj/levels/authoring/settings_parser.h>

#include <ioj/levels/authoring/input_readers.h>
#include <ioj/levels/configuration_validation.h>

namespace ioj::levels::authoring {
auto parse_settings(s7::Ast const& ast, s7::NodeIndex root) -> settings::Settings {
    auto settings{s7::read<settings::Settings>(ast, root)};
    validate_configuration(settings);
    return settings;
}
}
