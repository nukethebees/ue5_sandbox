#include <ioj/ismc/quat32.h>
#include <ioj/ismc/quat32_packing.h>
#include <ioj/ismc/render.h>
#include <ioj/ismc/transform.h>

#include <bit>
#include <cstddef>
#include <type_traits>

namespace ioj::ismc {

static_assert(std::endian::native == std::endian::little);
static_assert(std::is_standard_layout_v<PackedTransform>);
static_assert(std::is_trivially_copyable_v<PackedTransform>);
static_assert(sizeof(PackedTransform) == 16);
static_assert(alignof(PackedTransform) == 4);
static_assert(offsetof(PackedTransform, position) == 0);
static_assert(offsetof(PackedTransform, rotation) == 12);

static_assert(sizeof(Quat32) == 4);

}
