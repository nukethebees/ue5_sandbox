#include "SandboxCelestials/CelestialBackdropActor.h"

void ioj::FCelestialBackdropAppearanceSettings::apply_to(
    ioj::FCelestialBackdropSettings& target) const {
    target.terminator_softness = terminator_softness;
    target.surface = surface;
    target.accents = accents;
    target.clouds = clouds;
    target.atmosphere = atmosphere;
    target.rings = rings;
}
