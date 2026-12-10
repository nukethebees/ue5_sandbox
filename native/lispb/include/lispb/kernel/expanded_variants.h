#pragma once

#include <lispb/kernel/indices.h>
#include <lispb/kernel/operation_id.h>
#include <lispb/kernel/scalar_type.h>
#include <lispb/kernel/storage_kind.h>
#include <lispb/syntax/handle_range.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb::kernel {
struct Document;

class ExpandedVariants {
  public:
    auto expand(Document const& document, ModuleId module) -> lispb::HandleRange;
    void clear();
    auto size() const -> std::size_t { return operations_.size(); }
    auto operation(ExpandedVariantId const id) const -> OperationId {
        return operations_[id.value];
    }
    auto variant(ExpandedVariantId const id) const -> VariantId { return variants_[id.value]; }
    auto type(ExpandedVariantId const id) const -> ScalarType { return types_[id.value]; }
    auto storage(ExpandedVariantId id) const -> std::span<StorageKind const>;
  private:
    void expand_storage(Document const& document,
                        OperationId operation,
                        VariantId variant,
                        std::size_t operand_index,
                        std::vector<StorageKind>& storage);
    std::vector<OperationId> operations_;
    std::vector<VariantId> variants_;
    std::vector<ScalarType> types_;
    std::vector<lispb::HandleRange> storage_ranges_;
    std::vector<StorageKind> storage_;
};

}
