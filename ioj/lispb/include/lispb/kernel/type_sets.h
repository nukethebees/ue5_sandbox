#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb::kernel {
class TypeSets {
  public:
    // Finish appending child ranges before adding another entry.
    auto add(lispb::StringId name, lispb::SourceSpan span) -> TypeSetId;
    auto name(TypeSetId const id) const -> lispb::StringId { return name_[id.value]; }
    auto span(TypeSetId const id) const -> lispb::SourceSpan { return span_[id.value]; }
    auto types(TypeSetId id) const -> std::span<lispb::LanguageKeyword const>;
    void append_types(TypeSetId id, lispb::LanguageKeyword value);
    auto size() const -> std::size_t { return name_.size(); }
    void clear();
  private:
    std::vector<lispb::StringId> name_;
    std::vector<lispb::SourceSpan> span_;
    std::vector<lispb::HandleRange> types_ranges_;
    std::vector<lispb::LanguageKeyword> types_;
};
}
