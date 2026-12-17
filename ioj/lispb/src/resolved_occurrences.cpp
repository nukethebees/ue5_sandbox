#include <lispb/schema/resolved_occurrences.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb::schema {

auto ResolvedOccurrences::append() -> ResolvedOccurrenceId {
    auto const id{ResolvedOccurrenceId{static_cast<std::uint32_t>(type.size() + 1)}};
    physical_form.push_back(lispb::PhysicalTypeForm::unsupported);
    lispb::detail::append_defaults(type, cpp_type, object_spelling, physical_flags);

    return id;
}

auto ResolvedOccurrences::contains_value(ResolvedOccurrenceId const id) const -> bool {
    return physical_form[id] == lispb::PhysicalTypeForm::value &&
           physical_flags[id].names_semantic_type();
}

} // namespace lispb::schema
