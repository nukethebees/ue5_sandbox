#pragma once

#include <ioj/string_id.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

namespace lispb {
class TypeGraph;

struct TypeLayout {
    std::size_t size{};
    std::size_t alignment{};
};

enum class AlignmentKind : std::uint8_t { Derived, Explicit };

class TypeLayouts {
  public:
    // Supply all external constraints before resolving any dependent layout.
    void set_integer_storage(TypeId id, std::size_t bytes);
    void set_record_alignment(TypeId id, std::size_t bytes);

    auto integer_storage_bits(TypeId id, std::uint32_t logical_bits) const -> std::uint32_t;
    auto alignment_kind(TypeId id) const -> AlignmentKind;
    auto resolve(Diagnostics& diagnostics,
                 ioj::Strings const& strings,
                 TypeGraph const& graph,
                 TypeId id,
                 std::string_view context) -> ErrorOr<TypeLayout>;

  private:
    auto row_for(TypeId id) -> std::size_t;

    std::map<TypeId, std::size_t> rows_;
    std::vector<std::size_t> sizes_;
    std::vector<std::size_t> alignments_;
    std::vector<AlignmentKind> alignment_kinds_;
};
}
