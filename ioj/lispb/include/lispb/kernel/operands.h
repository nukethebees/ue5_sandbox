#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace lispb::kernel {
class Operands {
  public:
    // Finish appending child ranges before adding another entry.
    auto add(lispb::StringId name, lispb::SourceSpan span, bool is_component) -> OperandId;
    auto name(OperandId const id) const -> lispb::StringId { return name_[id.value]; }
    auto span(OperandId const id) const -> lispb::SourceSpan { return span_[id.value]; }
    auto is_component(OperandId const id) const -> bool { return is_component_[id.value]; }
    auto storage(OperandId id) const -> std::span<lispb::LanguageKeyword const>;
    void append_storage(OperandId id, lispb::LanguageKeyword value);
    auto size() const -> std::size_t { return name_.size(); }
    void clear();
  private:
    std::vector<lispb::StringId> name_;
    std::vector<lispb::SourceSpan> span_;
    std::vector<std::uint8_t> is_component_;
    std::vector<lispb::HandleRange> storage_ranges_;
    std::vector<lispb::LanguageKeyword> storage_;
};
}
