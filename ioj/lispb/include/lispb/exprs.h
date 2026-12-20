#pragma once

#include <ioj/enum_array.h>

#include <lispb/expr_id.h>
#include <lispb/module_lookups.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_id.h>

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
    // A macro's kind-local expression index selects its type, root form and macro_indices_ entry.
    // Macro row indices must remain stable throughout compilation and are independent
    // of expression indices even when their values coincide.
    void add_macros(ModuleLookups const& module_lookups) {
        auto const& forms{module_lookups.macro_forms};
        auto const count{static_cast<std::uint32_t>(forms.size())};

        auto& types{types_[ExprKind::Macro]};
        types.insert(types.end(), count, TypeId{0, TypeKind::Macro});
        root_forms_[ExprKind::Macro].append_range(forms);
        macro_indices_.append_range(std::views::iota(std::uint32_t{}, count));
    }

    void add_export_cpp(FormId form) {
        types_[ExprKind::ExportCpp].push_back(TypeId{0, TypeKind::ExportCpp});
        root_forms_[ExprKind::ExportCpp].push_back(form);
    }

    void add_export_s7(FormId form) {
        types_[ExprKind::ExportS7].push_back(TypeId{0, TypeKind::ExportS7});
        root_forms_[ExprKind::ExportS7].push_back(form);
    }

  private:
    ioj::EnumArray<std::vector<TypeId>, ExprKind> types_;
    ioj::EnumArray<std::vector<FormId>, ExprKind> root_forms_;

    // Macros
    std::vector<std::uint32_t> macro_indices_;
};
}
