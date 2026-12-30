#include "type_layouts.h"

#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/records.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string_view>

namespace lispb {
namespace {
auto scalar_layout(std::size_t bytes) -> TypeLayout {
    return {bytes, bytes};
}

auto align_size(std::size_t& size, std::size_t alignment) -> bool {
    auto const mask{alignment - 1};
    if (size > std::numeric_limits<std::size_t>::max() - mask) {
        return false;
    }

    size = (size + mask) & ~mask;
    return true;
}
}

auto TypeLayouts::row_for(TypeId id) -> std::size_t {
    auto const [it, inserted]{rows_.try_emplace(id, sizes_.size())};
    if (inserted) {
        sizes_.push_back(0);
        alignments_.push_back(0);
        alignment_kinds_.push_back(AlignmentKind::Derived);
    }

    return it->second;
}

void TypeLayouts::set_integer_storage(TypeId id, std::size_t bytes) {
    auto const row{row_for(id)};
    assert(is_integer(id.kind()) && bytes && !sizes_[row]);
    sizes_[row] = bytes;
    alignments_[row] = bytes;
}

void TypeLayouts::set_record_alignment(TypeId id, std::size_t bytes) {
    auto const row{row_for(id)};
    assert(id.kind() == TypeKind::Record && bytes && !sizes_[row]);
    alignments_[row] = bytes;
    alignment_kinds_[row] = AlignmentKind::Explicit;
}

auto TypeLayouts::integer_storage_bits(TypeId id, std::uint32_t logical_bits) const
    -> std::uint32_t {
    assert(is_integer(id.kind()));
    auto const it{rows_.find(id)};
    if (it != rows_.end() && sizes_[it->second]) {
        return static_cast<std::uint32_t>(sizes_[it->second] * 8);
    }

    return cpp::storage_bits(logical_bits);
}

auto TypeLayouts::alignment_kind(TypeId id) const -> AlignmentKind {
    auto const it{rows_.find(id)};
    return it == rows_.end() ? AlignmentKind::Derived : alignment_kinds_[it->second];
}

auto TypeLayouts::resolve(Diagnostics& diagnostics,
                          ioj::Strings const& strings,
                          TypeGraph const& graph,
                          TypeId id,
                          std::string_view context) -> ErrorOr<TypeLayout> {
    using Result = ErrorOr<TypeLayout>;
    auto const row{row_for(id)};
    if (sizes_[row]) {
        return TypeLayout{sizes_[row], alignments_[row]};
    }

    auto const unsupported = [&](std::string_view reason) {
        ioj::StringDecodeBuffer buffer;
        return err<Result>(diagnostics.add<DiagnosticKind::UnsupportedPhysicalLayout>(
            {}, context, std::format("'{}' {}", strings.view(graph.name(id), buffer), reason)));
    };
    auto const dependency = [&](TypeId child) {
        return resolve(diagnostics, strings, graph, child, context);
    };

    constexpr auto max_size{std::numeric_limits<std::size_t>::max()};
    TypeLayout layout;
    switch (id.kind()) {
        case TypeKind::Boolean:
            layout = scalar_layout(1);
            break;
        case TypeKind::EnumArray: {
            auto const& arrays{graph.enum_arrays()};
            auto const index{id.enum_array().value()};
            auto const count{graph.enums().values(arrays.index_type[index]).size()};
            auto const element{dependency(arrays.value_type[index])};
            RETURN_IF_ERROR(element);
            if (!count || count > max_size / element->size) {
                return unsupported("has an unrepresentable array size");
            }

            layout = {count * element->size, element->alignment};
            break;
        }
        case TypeKind::Record:
            if (!graph.records().packed[id.record().value()]) {
                layout.alignment = 1;
                for (auto member : graph.records().members(id)) {
                    auto const field{dependency(graph.records().member_type[member])};
                    RETURN_IF_ERROR(field);
                    if (!align_size(layout.size, field->alignment) ||
                        layout.size > max_size - field->size) {
                        return unsupported("has an unrepresentable member extent");
                    }

                    layout.size += field->size;
                    layout.alignment = std::max(layout.alignment, field->alignment);
                }

                if (alignment_kinds_[row] == AlignmentKind::Explicit) {
                    if (alignments_[row] < layout.alignment) {
                        return err<Result>(diagnostics.add<DiagnosticKind::InvalidMappedAlignment>(
                            {},
                            graph.name(id),
                            std::format("natural alignment is {} bytes", layout.alignment)));
                    }

                    layout.alignment = alignments_[row];
                }

                layout.size = std::max(layout.size, std::size_t{1});
                if (!align_size(layout.size, layout.alignment)) {
                    return unsupported("has an unrepresentable padded size");
                }

                break;
            }
            [[fallthrough]];
        case TypeKind::SignedInteger:
        case TypeKind::UnsignedInteger:
        case TypeKind::FloatingPoint:
        case TypeKind::IntegerScalar:
        case TypeKind::FloatingPointScalar:
        case TypeKind::Enumeration:
        case TypeKind::TaggedUnion: {
            auto const bits{graph.bit_width(id)};
            if (!bits || bits > 64) {
                return unsupported("requires an encoding between 1 and 64 bits");
            }

            layout = scalar_layout(cpp::storage_bits(bits) / 8);
            break;
        }
        case TypeKind::Table:
            return unsupported("is a table and cannot be stored by value");
        default:
            return unsupported("has no physical representation");
    }

    sizes_[row] = layout.size;
    alignments_[row] = layout.alignment;
    return layout;
}
}
