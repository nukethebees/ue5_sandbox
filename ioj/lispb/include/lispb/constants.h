#pragma once

#include <ioj/frame_array.h>
#include <ioj/virtual_array.h>

#include <lispb/builtin_function.h>
#include <lispb/constant_id.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <utility>

namespace lispb {
class Constants {
  public:
    auto add(Exprs const& exprs, ExprId expression) -> ConstantId {
        // Record payloads publish their arguments before the parent takes a row.
        auto const payload{add_payload(exprs, expression)};
        ConstantId const id{kinds_.size()};
        kinds_.push_back(expression.kind());
        types_.push_back(exprs.type(expression));
        root_forms_.push_back(exprs.origin(expression));
        payload_indices_.push_back(payload);

        return id;
    }

    auto materialize(ConstantId id, Exprs& exprs) const -> ExprId {
        auto const row{id.value()};
        assert(row < kinds_.size());
        auto const form{root_forms_[row]};
        auto const index{payload_indices_[row]};

        switch (kinds_[row]) {
            case ExprKind::ExportCpp:
                return exprs.add_export_cpp(form);
            case ExprKind::ExportS7:
                return exprs.add_export_s7(form);
            case ExprKind::ExportConfig:
                return exprs.add_export_config(form, export_configs_[index]);
            case ExprKind::IntegerLiteral:
                return exprs.add_integer(form, types_[row], integers_[index]);
            case ExprKind::Float32Literal:
                return exprs.add_typed_float32(form, types_[row], float32_values_[index]);
            case ExprKind::Float64Literal:
                return exprs.add_typed_float64(form, types_[row], float64_values_[index]);
            case ExprKind::BooleanLiteral:
                return exprs.add_boolean(form, booleans_[index]);
            case ExprKind::Enumeration:
                return exprs.add_enumeration(form, types_[row], index);
            case ExprKind::Record: {
                auto const children{record_arguments_[index]};
                ioj::FrameArray<ExprId> arguments;
                arguments.reserve(static_cast<std::uint32_t>(children.size()));
                for (auto const child : children) {
                    arguments.push_back(materialize(child, exprs));
                }

                return exprs.add_record(form, types_[row], arguments.view());
            }
            case ExprKind::StringLiteral:
                return exprs.add_string(form, strings_[index]);
            case ExprKind::Syntax:
                return exprs.add_syntax(form, quoted_forms_[index]);
            case ExprKind::Type:
                return exprs.add_type(form, type_values_[index]);
            case ExprKind::BuiltinFunction:
                return exprs.add_builtin_function(form, builtin_functions_[index]);
        }

        std::unreachable();
    }

  private:
    auto add_payload(Exprs const& exprs, ExprId expression) -> std::uint32_t {
        auto const append = [](auto& values, auto value) {
            auto const index{values.size()};
            values.push_back(value);
            return index;
        };

        switch (expression.kind()) {
            case ExprKind::ExportConfig:
                return append(export_configs_, exprs.export_config(expression));
            case ExprKind::IntegerLiteral:
                return append(integers_, exprs.integer(expression));
            case ExprKind::Float32Literal:
                return append(float32_values_, exprs.float32(expression));
            case ExprKind::Float64Literal:
                return append(float64_values_, exprs.float64(expression));
            case ExprKind::BooleanLiteral:
                return append(booleans_, exprs.boolean(expression));
            case ExprKind::Enumeration:
                return exprs.enumerator(expression);
            case ExprKind::Record: {
                auto const children{exprs.record_arguments(expression)};
                ioj::FrameArray<ConstantId> arguments;
                arguments.reserve(static_cast<std::uint32_t>(children.size()));
                for (auto const child : children) {
                    arguments.push_back(add(exprs, child));
                }

                return record_arguments_.append(arguments.view());
            }
            case ExprKind::StringLiteral:
                return append(strings_, exprs.string(expression));
            case ExprKind::Syntax:
                return append(quoted_forms_, exprs.quoted(expression));
            case ExprKind::Type:
                return append(type_values_, exprs.type_value(expression));
            case ExprKind::BuiltinFunction:
                return append(builtin_functions_, exprs.builtin_function(expression));
            case ExprKind::ExportCpp:
            case ExprKind::ExportS7:
                return 0;
        }

        std::unreachable();
    }

    ioj::VirtualArray<ExprKind> kinds_;
    ioj::VirtualArray<TypeId> types_;
    ioj::VirtualArray<FormId> root_forms_;
    ioj::VirtualArray<std::uint32_t> payload_indices_;

    ioj::VirtualArray<ExportConfig> export_configs_;
    ioj::VirtualArray<SignedMagnitude> integers_;
    ioj::VirtualArray<float> float32_values_;
    ioj::VirtualArray<double> float64_values_;
    ioj::VirtualArray<std::uint8_t> booleans_;
    ListColumn<ConstantId> record_arguments_;
    ioj::VirtualArray<StringId> strings_;
    ioj::VirtualArray<FormId> quoted_forms_;
    ioj::VirtualArray<TypeId> type_values_;
    ioj::VirtualArray<BuiltinFunction> builtin_functions_;
};
}
