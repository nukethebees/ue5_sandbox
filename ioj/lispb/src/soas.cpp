#include <lispb/soas.h>

#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <limits>

namespace lispb {

void Soas::append_column(StringId name, TypeId type) {
    assert(column_name.size() < std::numeric_limits<std::uint32_t>::max());
    column_name.push_back(name);
    column_type.push_back(type);
}

}
