#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/indices.h>
#include <lispb/kernel/operation_id.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace lispb::kernel {
class Modules {
  public:
    // Finish appending child ranges before adding another entry.
    auto add(lispb::StringId name, lispb::SourceSpan span) -> ModuleId;
    auto name(ModuleId const id) const -> lispb::StringId { return name_[id.value]; }
    auto span(ModuleId const id) const -> lispb::SourceSpan { return span_[id.value]; }
    auto type_sets(ModuleId id) const -> std::span<TypeSetId const>;
    void append_type_sets(ModuleId id, TypeSetId value);
    auto operations(ModuleId id) const -> std::span<OperationId const>;
    void append_operations(ModuleId id, OperationId value);
    auto emission(ModuleId const id) const -> std::optional<EmissionId> const& {
        return emission_[id.value];
    }
    auto emission(ModuleId const id) -> std::optional<EmissionId>& { return emission_[id.value]; }
    auto expanded_variants(ModuleId const id) const -> lispb::HandleRange {
        return expanded_variants_[id.value];
    }
    auto expanded_variants(ModuleId const id) -> lispb::HandleRange& {
        return expanded_variants_[id.value];
    }
    auto size() const -> std::size_t { return name_.size(); }
    void clear();
  private:
    std::vector<lispb::HandleRange> expanded_variants_;
    std::vector<lispb::StringId> name_;
    std::vector<lispb::SourceSpan> span_;
    std::vector<lispb::HandleRange> type_sets_ranges_;
    std::vector<TypeSetId> type_sets_;
    std::vector<lispb::HandleRange> operations_ranges_;
    std::vector<OperationId> operations_;
    std::vector<std::optional<EmissionId>> emission_;
};
}
