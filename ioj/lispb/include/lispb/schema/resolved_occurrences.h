#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/physical_type_use_flags.h>
#include <lispb/schema/indices.h>

#include <cstdint>

namespace lispb::schema {

struct ResolvedOccurrences {
    using Index = OneBasedIndex<ResolvedOccurrenceId>;

    [[nodiscard]] auto append() -> ResolvedOccurrenceId;
    [[nodiscard]] auto contains_value(ResolvedOccurrenceId id) const -> bool;

    IndexedColumn<TypeId, Index> type;
    IndexedColumn<lispb::cpp::CppTypeId, Index> cpp_type;
    IndexedColumn<lispb::PhysicalTypeForm, Index> physical_form;
    IndexedColumn<StringId, Index> object_spelling;
    IndexedColumn<lispb::PhysicalTypeUseFlags, Index> physical_flags;
};

} // namespace lispb::schema
