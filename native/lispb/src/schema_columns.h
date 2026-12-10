#pragma once

namespace lispb::detail {

template <typename... Columns>
void clear_schema_columns(Columns&... columns) {
    (columns.clear(), ...);
}

}
