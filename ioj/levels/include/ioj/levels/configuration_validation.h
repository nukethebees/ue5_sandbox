#pragma once

#include <ioj/levels/mine_placements.h>
#include <ioj/settings/settings.h>

#include <span>

namespace ioj::levels {
void validate_configuration(settings::Settings const& settings);
void validate_minefield_radii(std::span<Minefield const> fields);
}
