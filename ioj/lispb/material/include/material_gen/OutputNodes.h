#pragma once

#include <lispb/language_keyword.h>
#include <material_gen/Indices.h>
#include <material_gen/SourceSpan.h>

#include <cstddef>
#include <cstdint>
#include <ranges>
#include <vector>

namespace material_synth {
struct OutputNodes {
    auto append(lispb::LanguageKeyword output_kind, NodeHandle output_node, SourceSpan output_span)
        -> NamedNodeId {
        auto const id{NamedNodeId{static_cast<std::uint32_t>(size())}};
        kind.push_back(output_kind);
        node.push_back(output_node);
        span.push_back(output_span);
        return id;
    }
    auto size() const -> std::size_t { return kind.size(); }
    auto handles() const {
        return std::views::iota(std::uint32_t{}, static_cast<std::uint32_t>(size())) |
               std::views::transform([](std::uint32_t index) { return NamedNodeId{index}; });
    }
    std::vector<lispb::LanguageKeyword> kind;
    std::vector<NodeHandle> node;
    std::vector<SourceSpan> span;
};
}
