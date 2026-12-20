#pragma once

#include <lispb/expr_id.h>
#include <lispb/module_lookups.h>
#include <lispb/semantic_indices.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <ranges>
#include <vector>

namespace lispb {
class Exprs {
  public:
    using Id = ExprId;
    using Kind = ExprKind;
    using Index = ExprLocalIdx;

    // Requires completed macro registration. Appends expressions in macro-row order.
    // Macro rows must remain stable throughout compilation and are independent of
    // ExprLocalIdx. Macro expressions need not occupy the first rows of Exprs.
    void add_macros(ModuleLookups const& module_lookups) {
        auto const& forms{module_lookups.macro_forms};
        auto const count{static_cast<std::uint32_t>(forms.size())};

        kinds_.insert(kinds_.end(), count, ExprKind::Macro);
        types_.insert(types_.end(), count, TypeId::macro());
        root_forms_.append_range(forms);
        macro_indices_.append_range(std::views::iota(std::uint32_t{}, count));
    }

  private:
    std::vector<ExprKind> kinds_;
    std::vector<TypeId> types_;
    std::vector<FormId> root_forms_;

    // Macros
    std::vector<std::uint32_t> macro_indices_;
};
}
