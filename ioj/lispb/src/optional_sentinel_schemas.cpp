#include <lispb/schema/declarations/optional_sentinel_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto OptionalSentinelSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto OptionalSentinelSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    cpp_projection.push_back({});
    name.push_back({});
    source.push_back({});
    sentinel.push_back({});
    return DeclarationHandle{
        (static_cast<std::uint32_t>(LanguageKeyword::optional_sentinel) << 24) | (index + 1)};
}
void OptionalSentinelSchemas::clear() {
    detail::clear_schema_columns(cpp_projection, name, source, sentinel);
}

}
