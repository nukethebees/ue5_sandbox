#pragma once

#include <ioj/enum_array.h>

#include <lispb/expr_id.h>
#include <lispb/language_keyword.h>
#include <lispb/module_lookups.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <vector>

namespace lispb {
class Exprs {
  public:
    using Id = ExprId;
    using Kind = ExprKind;
    using Index = ExprLocalIdx;

    void add_macros(ModuleLookups const& module_lookups) {
        auto const count{module_lookups.declaration_count()};
        for (std::size_t row{}; row < count; ++row) {
            if (module_lookups.declaration_kind(row) != LanguageKeyword::Macro) {
                break;
            }

            types_[ExprKind::Macro].push_back(TypeId::make_macro());
            root_forms_[ExprKind::Macro].push_back(module_lookups.declaration_form(row));
        }
    }

    void add_export_cpp(FormId form) {
        types_[ExprKind::ExportCpp].push_back(TypeId::make_export_cpp());
        root_forms_[ExprKind::ExportCpp].push_back(form);
    }

    void add_export_s7(FormId form) {
        types_[ExprKind::ExportS7].push_back(TypeId::make_export_s7());
        root_forms_[ExprKind::ExportS7].push_back(form);
    }

  private:
    ioj::EnumArray<std::vector<TypeId>, ExprKind> types_;
    ioj::EnumArray<std::vector<FormId>, ExprKind> root_forms_;
};
}
