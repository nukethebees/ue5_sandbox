#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace lispb {

struct TableColumn {
    std::string name;
    std::vector<SoaMemberId> path;
};

struct Table {
    std::map<StringId, SoaMemberId> direct;
    std::vector<TableColumn> columns;
    std::vector<SoaMemberId> mask_members;
    std::uint8_t mapped{};
};

struct ColumnReference {
    std::size_t begin;
    std::size_t end;
    std::vector<StringId> path;
};

struct SoaBody {
    std::vector<SoaMemberId> append;
    std::string text;
    std::vector<ColumnReference> columns;
};
using SoaBodies = std::map<DeclarationHandle, std::map<FunctionSchemaId, SoaBody>>;
struct SoaTypes {
    using Index = TaggedIndex<TypeId, LanguageKeyword::table>;

    [[nodiscard]] auto columns_of(TypeId id) const -> std::span<SoaColumnId const>;
    void set_columns(TypeId id, std::span<SoaColumnId const> values);

    IndexedColumn<SemanticRange, Index> columns;
    std::vector<SoaColumnId> columns_values;
    IndexedColumn<ResolvedOccurrenceId, Index> equivalent_type;
};

} // namespace lispb
