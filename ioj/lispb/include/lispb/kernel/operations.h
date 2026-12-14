#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/indices.h>
#include <lispb/kernel/operation_id.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb::kernel {
class Operations {
  public:
    // Finish appending child ranges before adding another entry.
    auto add(lispb::LanguageKeyword kind, lispb::StringId name, lispb::SourceSpan span)
        -> OperationId;
    auto name(OperationId const id) const -> lispb::StringId { return name_[id.index()]; }
    auto span(OperationId const id) const -> lispb::SourceSpan { return span_[id.index()]; }
    auto type_set(OperationId const id) const -> TypeSetId { return type_set_[id.index()]; }
    auto type_set(OperationId const id) -> TypeSetId& { return type_set_[id.index()]; }
    auto output(OperationId const id) const -> lispb::StringId { return output_[id.index()]; }
    auto output(OperationId const id) -> lispb::StringId& { return output_[id.index()]; }
    auto expression(OperationId const id) const -> ExpressionId { return expression_[id.index()]; }
    auto expression(OperationId const id) -> ExpressionId& { return expression_[id.index()]; }
    auto aliasing(OperationId const id) const -> lispb::LanguageKeyword {
        return aliasing_[id.index()];
    }
    auto aliasing(OperationId const id) -> lispb::LanguageKeyword& { return aliasing_[id.index()]; }
    auto operands(OperationId id) const -> std::span<OperandId const>;
    void append_operands(OperationId id, OperandId value);
    auto components(OperationId id) const -> std::span<lispb::StringId const>;
    void append_components(OperationId id, lispb::StringId value);
    auto variants(OperationId id) const -> std::span<VariantId const>;
    void append_variants(OperationId id, VariantId value);
    auto size() const -> std::size_t { return name_.size(); }
    void clear();
  private:
    std::vector<lispb::StringId> name_;
    std::vector<lispb::SourceSpan> span_;
    std::vector<TypeSetId> type_set_;
    std::vector<lispb::StringId> output_;
    std::vector<ExpressionId> expression_;
    std::vector<lispb::LanguageKeyword> aliasing_;
    std::vector<lispb::HandleRange> operands_ranges_;
    std::vector<OperandId> operands_;
    std::vector<lispb::HandleRange> components_ranges_;
    std::vector<lispb::StringId> components_;
    std::vector<lispb::HandleRange> variants_ranges_;
    std::vector<VariantId> variants_;
};
}
