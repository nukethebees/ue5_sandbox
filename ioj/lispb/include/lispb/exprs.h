#pragma once

#include <ioj/enum_array.h>

#include <lispb/expr_id.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/module_lookups.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_id.h>
#include <lispb/value_id.h>

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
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

    auto add_integer(FormId form, SignedMagnitude value) -> ValueId {
        integers_.push_back(value);
        return append(ValueKind::Integer, form, integers_.size() - 1);
    }

    auto add_float32(FormId form, float value) -> ValueId {
        float32_values_.push_back(value);
        return append(ValueKind::Float32, form, float32_values_.size() - 1);
    }

    auto add_float64(FormId form, double value) -> ValueId {
        float64_values_.push_back(value);
        return append(ValueKind::Float64, form, float64_values_.size() - 1);
    }

    auto add_boolean(FormId form, std::uint8_t value) -> ValueId {
        booleans_.push_back(value);
        return append(ValueKind::Boolean, form, booleans_.size() - 1);
    }

    auto add_string(FormId form, StringId value) -> ValueId {
        strings_.push_back(value);
        return append(ValueKind::String, form, strings_.size() - 1);
    }

    auto origin(ValueId id) const -> FormId {
        assert(id.kind() <= ValueKind::Syntax);
        if (id.kind() == ValueKind::Syntax) {
            return FormId::from_raw(id.index());
        }

        return origins_[static_cast<std::size_t>(id.kind())][id.index()];
    }

    auto integer(ValueId id) const -> SignedMagnitude {
        assert(id.kind() == ValueKind::Integer);
        return integers_[id.index()];
    }

    auto is_float(ValueId id) const -> bool {
        return id.kind() == ValueKind::Float32 || id.kind() == ValueKind::Float64;
    }

    auto float32(ValueId id) const -> float {
        assert(id.kind() == ValueKind::Float32);
        return float32_values_[id.index()];
    }

    auto float64(ValueId id) const -> double {
        assert(id.kind() == ValueKind::Float64);
        return float64_values_[id.index()];
    }

    auto float_as_double(ValueId id) const -> double {
        return id.kind() == ValueKind::Float32 ? static_cast<double>(float32(id)) : float64(id);
    }

    auto boolean(ValueId id) const -> bool {
        assert(id.kind() == ValueKind::Boolean);
        return booleans_[id.index()] != 0;
    }

    auto string(ValueId id) const -> StringId {
        assert(id.kind() == ValueKind::String);
        return strings_[id.index()];
    }

    auto quoted(Forms const& forms, ValueId id) const -> FormId {
        assert(id.kind() == ValueKind::Syntax);
        return forms.children(origin(id))[1];
    }

  private:
    auto append(ValueKind kind, FormId origin, std::size_t index) -> ValueId {
        auto& origins{origins_[static_cast<std::size_t>(kind)]};
        assert(origins.size() == index);

        origins.push_back(origin);
        return ValueId{static_cast<std::uint32_t>(index), kind};
    }

    ioj::EnumArray<std::vector<TypeId>, ExprKind> types_;
    ioj::EnumArray<std::vector<FormId>, ExprKind> root_forms_;

    std::array<std::vector<FormId>, static_cast<std::size_t>(ValueKind::Syntax)> origins_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
};
}
