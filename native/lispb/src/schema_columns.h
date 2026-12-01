#pragma once

namespace lispb::codegen::detail {

template <typename... Columns>
void clear_schema_columns(Columns&... columns) {
    (columns.clear(), ...);
}

}
