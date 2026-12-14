#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/slate/range.h>

#include <cstddef>
#include <vector>
namespace lispb::slate {

struct Declarations {
    std::vector<lispb::StringId> names;
    std::vector<Range> functions;
    std::vector<lispb::LanguageKeyword> kinds;
    [[nodiscard]] auto size() const -> std::size_t { return names.size(); }
    [[nodiscard]] auto empty() const -> bool { return names.empty(); }
};

}
