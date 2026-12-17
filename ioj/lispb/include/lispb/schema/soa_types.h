#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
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
    std::vector<SoaColumnId> path;
};

struct Table {
    std::map<StringId, SoaColumnId> direct;
    std::vector<TableColumn> columns;
    std::vector<SoaColumnId> mask_members;
    std::uint8_t mapped{};
};

} // namespace lispb
