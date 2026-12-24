#include <ioj/ui/entity_overlay.h>
#include <ioj/ui/radar.h>

#include <cstddef>
#include <type_traits>

namespace ioj::ui::entity_overlay {

static_assert(sizeof(Instance) == sizeof(float) * 6);
static_assert(std::is_standard_layout_v<Instance>);
static_assert(std::is_trivially_copyable_v<Instance>);
static_assert(offsetof(Instance, world_position) == 0);
static_assert(offsetof(Instance, health) == sizeof(float) * 3);
static_assert(offsetof(Instance, world_radius) == sizeof(float) * 4);
static_assert(offsetof(Instance, display_data) == sizeof(float) * 5);

}

namespace ioj::ui::radar {

static_assert(sizeof(Instance) == 24);
static_assert(std::is_standard_layout_v<Instance>);
static_assert(std::is_trivially_copyable_v<Instance>);
static_assert(offsetof(Instance, radar_position) == 0);
static_assert(offsetof(Instance, size_scale) == 12);
static_assert(offsetof(Instance, packed_color) == 16);
static_assert(offsetof(Instance, packed_glyph_and_flags) == 20);

}
