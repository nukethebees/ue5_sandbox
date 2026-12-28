#pragma once

#include <ioj/enum_array.h>

#include <lispb/builtin_function.h>
#include <lispb/expr_id.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace lispb {
struct ExportConfig {
    BuiltinFunction operation;
    std::uint32_t row;
};

class Exprs {
  public:
    using Id = ExprId;
    using Kind = ExprKind;
    using Index = ExprLocalIdx;

    void add_macro(FormId form) { append(ExprKind::Macro, form, TypeId::make_macro()); }

    auto add_export_cpp(FormId form) -> ExprId {
        return append(ExprKind::ExportCpp, form, TypeId::make_export_cpp());
    }

    auto add_export_s7(FormId form) -> ExprId {
        return append(ExprKind::ExportS7, form, TypeId::make_export_s7());
    }

    auto add_export_config(FormId form, ExportConfig value) -> ExprId {
        export_configs_.push_back(value);
        return append(ExprKind::ExportConfig, form, TypeId::make_nil(), export_configs_.size() - 1);
    }

    auto add_integer(FormId form, TypeId type, SignedMagnitude value) -> ExprId {
        assert(is_integer(type.kind()));
        integers_.push_back(value);
        return append(ExprKind::IntegerLiteral, form, type, integers_.size() - 1);
    }

    auto add_float32(FormId form, float value) -> ExprId {
        return add_typed_float32(
            form, TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary32), value);
    }

    auto add_typed_float32(FormId form, TypeId type, float value) -> ExprId {
        assert(type.kind() == TypeKind::FloatingPointScalar ||
               type == TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary32));
        float32_values_.push_back(value);
        return append(ExprKind::Float32Literal, form, type, float32_values_.size() - 1);
    }

    auto add_float64(FormId form, double value) -> ExprId {
        return add_typed_float64(
            form, TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary64), value);
    }

    auto add_typed_float64(FormId form, TypeId type, double value) -> ExprId {
        assert(type.kind() == TypeKind::FloatingPointScalar ||
               type == TypeId::make_floating_point(FloatingPointFormat::Ieee754Binary64));
        float64_values_.push_back(value);
        return append(ExprKind::Float64Literal, form, type, float64_values_.size() - 1);
    }

    auto add_boolean(FormId form, std::uint8_t value) -> ExprId {
        booleans_.push_back(value);
        return append(ExprKind::BooleanLiteral, form, TypeId::make_boolean(), booleans_.size() - 1);
    }

    auto add_enumeration(FormId form, TypeId type, std::uint32_t enumerator) -> ExprId {
        assert(type.kind() == TypeKind::Enumeration);
        enumerators_.push_back(enumerator);
        return append(ExprKind::Enumeration, form, type, enumerators_.size() - 1);
    }

    auto add_record(FormId form, TypeId type, std::span<ExprId const> arguments) -> ExprId {
        assert(type.kind() == TypeKind::Record);
        return append(ExprKind::Record, form, type, record_arguments_.append(arguments));
    }

    auto add_string(FormId form, StringId value) -> ExprId {
        strings_.push_back(value);
        return append(ExprKind::StringLiteral, form, TypeId::make_nil(), strings_.size() - 1);
    }

    auto add_syntax(FormId form, FormId operand) -> ExprId {
        quoted_forms_.push_back(operand);
        return append(ExprKind::Syntax, form, TypeId::make_nil(), quoted_forms_.size() - 1);
    }

    auto add_type(FormId form, TypeId value) -> ExprId {
        type_values_.push_back(value);
        return append(ExprKind::Type, form, TypeId::make_nil(), type_values_.size() - 1);
    }

    auto add_builtin_function(FormId form, BuiltinFunction value) -> ExprId {
        builtin_functions_.push_back(value);
        return append(
            ExprKind::BuiltinFunction, form, TypeId::make_nil(), builtin_functions_.size() - 1);
    }

    auto add_unknown(FormId form, TypeId type) -> ExprId {
        assert(type.is_valid() && type != TypeId::make_nil());
        return append(ExprKind::Unknown, form, type);
    }

    auto origin(ExprId id) const -> FormId { return root_forms_[id.kind()][id.index()]; }
    auto type(ExprId id) const -> TypeId { return types_[id.kind()][id.index()]; }

    auto export_config(ExprId id) const -> ExportConfig {
        assert(id.kind() == ExprKind::ExportConfig);
        return export_configs_[id.index()];
    }

    auto integer(ExprId id) const -> SignedMagnitude {
        assert(id.kind() == ExprKind::IntegerLiteral);
        return integers_[id.index()];
    }

    auto is_float(ExprId id) const -> bool {
        return id.kind() == ExprKind::Float32Literal || id.kind() == ExprKind::Float64Literal;
    }

    auto float32(ExprId id) const -> float {
        assert(id.kind() == ExprKind::Float32Literal);
        return float32_values_[id.index()];
    }

    auto float64(ExprId id) const -> double {
        assert(id.kind() == ExprKind::Float64Literal);
        return float64_values_[id.index()];
    }

    auto boolean(ExprId id) const -> bool {
        assert(id.kind() == ExprKind::BooleanLiteral);
        return booleans_[id.index()] != 0;
    }

    auto enumerator(ExprId id) const -> std::uint32_t {
        assert(id.kind() == ExprKind::Enumeration);
        return enumerators_[id.index()];
    }

    auto record_arguments(ExprId id) const -> std::span<ExprId const> {
        assert(id.kind() == ExprKind::Record);
        return record_arguments_[id.index()];
    }

    auto string(ExprId id) const -> StringId {
        assert(id.kind() == ExprKind::StringLiteral);
        return strings_[id.index()];
    }

    auto quoted(ExprId id) const -> FormId {
        assert(id.kind() == ExprKind::Syntax);
        return quoted_forms_[id.index()];
    }

    auto type_value(ExprId id) const -> TypeId {
        assert(id.kind() == ExprKind::Type);
        return type_values_[id.index()];
    }

    auto builtin_function(ExprId id) const -> BuiltinFunction {
        assert(id.kind() == ExprKind::BuiltinFunction);
        return builtin_functions_[id.index()];
    }

  private:
    auto append(ExprKind kind, FormId form, TypeId type) -> ExprId {
        return append(kind, form, type, root_forms_[kind].size());
    }

    auto append(ExprKind kind, FormId form, TypeId type, std::size_t index) -> ExprId {
        auto& roots{root_forms_[kind]};
        auto& types{types_[kind]};
        assert(roots.size() == index);
        assert(types.size() == index);

        roots.push_back(form);
        types.push_back(type);
        return ExprId{static_cast<std::uint32_t>(index), kind};
    }

    ioj::EnumArray<std::vector<TypeId>, ExprKind> types_;
    ioj::EnumArray<std::vector<FormId>, ExprKind> root_forms_;

    std::vector<ExportConfig> export_configs_;
    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<std::uint32_t> enumerators_;
    ListColumn<ExprId> record_arguments_;
    std::vector<StringId> strings_;
    std::vector<FormId> quoted_forms_;
    std::vector<TypeId> type_values_;
    std::vector<BuiltinFunction> builtin_functions_;
};
}
