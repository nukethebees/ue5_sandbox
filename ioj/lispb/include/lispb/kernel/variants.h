#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace lispb::kernel {
class Variants {
  public:
    auto add(lispb::LanguageKeyword kind,
             lispb::StringId name,
             std::optional<OperandId> target,
             lispb::SourceSpan span) -> VariantId;
    auto kind(VariantId const id) const -> lispb::LanguageKeyword { return kind_[id.value]; }
    auto name(VariantId const id) const -> lispb::StringId { return name_[id.value]; }
    auto target(VariantId const id) const -> std::optional<OperandId> { return target_[id.value]; }
    auto span(VariantId const id) const -> lispb::SourceSpan { return span_[id.value]; }
    auto size() const -> std::size_t { return kind_.size(); }
    void clear();
  private:
    std::vector<lispb::LanguageKeyword> kind_;
    std::vector<lispb::StringId> name_;
    std::vector<std::optional<OperandId>> target_;
    std::vector<lispb::SourceSpan> span_;
};
}
