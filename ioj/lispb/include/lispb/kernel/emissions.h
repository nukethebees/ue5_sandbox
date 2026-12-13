#pragma once

#include <lispb/indices.h>
#include <lispb/kernel/indices.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace lispb::kernel {
class Emissions {
  public:
    auto add(lispb::SourceSpan span) -> EmissionId;
    auto span(EmissionId const id) const -> lispb::SourceSpan { return span_[id.value]; }
    auto header(EmissionId const id) const -> lispb::StringId { return header_[id.value]; }
    auto header(EmissionId const id) -> lispb::StringId& { return header_[id.value]; }
    auto source(EmissionId const id) const -> lispb::StringId { return source_[id.value]; }
    auto source(EmissionId const id) -> lispb::StringId& { return source_[id.value]; }
    auto tests(EmissionId const id) const -> std::optional<lispb::StringId> {
        return tests_[id.value];
    }
    auto tests(EmissionId const id) -> std::optional<lispb::StringId>& { return tests_[id.value]; }
    auto header_include(EmissionId const id) const -> lispb::StringId {
        return header_include_[id.value];
    }
    auto header_include(EmissionId const id) -> lispb::StringId& {
        return header_include_[id.value];
    }
    auto cpp_namespace(EmissionId const id) const -> lispb::StringId {
        return cpp_namespace_[id.value];
    }
    auto cpp_namespace(EmissionId const id) -> lispb::StringId& { return cpp_namespace_[id.value]; }
    auto size() const -> std::size_t { return span_.size(); }
    void clear();
  private:
    std::vector<lispb::SourceSpan> span_;
    std::vector<lispb::StringId> header_;
    std::vector<lispb::StringId> source_;
    std::vector<std::optional<lispb::StringId>> tests_;
    std::vector<lispb::StringId> header_include_;
    std::vector<lispb::StringId> cpp_namespace_;
};
}
