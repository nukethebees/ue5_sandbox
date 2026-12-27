#pragma once

#include <lispb/builtin_function.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/indices.h>
#include <lispb/resolved_symbol.h>
#include <lispb/signed_magnitude.h>

#include <cassert>
#include <cstdint>
#include <utility>
#include <vector>

namespace lispb {
class Constants {
  public:
    auto add(Exprs const& exprs, ExprId expression) -> ConstantId {
        auto const kind{expression.kind()};
        auto const form{exprs.origin(expression)};
        auto const append = [&](auto& values, auto value) {
            assert(std::in_range<std::uint32_t>(kinds_.size()));
            ConstantId const id{static_cast<std::uint32_t>(kinds_.size())};
            kinds_.push_back(kind);
            root_forms_.push_back(form);
            payload_indices_.push_back(static_cast<std::uint32_t>(values.size()));
            values.push_back(value);
            return id;
        };

        switch (kind) {
            case ExprKind::IntegerLiteral:
                return append(integers_, exprs.integer(expression));
            case ExprKind::Float32Literal:
                return append(float32_values_, exprs.float32(expression));
            case ExprKind::Float64Literal:
                return append(float64_values_, exprs.float64(expression));
            case ExprKind::BooleanLiteral:
                return append(booleans_, exprs.boolean(expression));
            case ExprKind::StringLiteral:
                return append(strings_, exprs.string(expression));
            case ExprKind::Syntax:
                return append(quoted_forms_, exprs.quoted(expression));
            case ExprKind::BuiltinFunction:
                return append(builtin_functions_, exprs.builtin_function(expression));
            default:
                std::unreachable();
        }
    }

    auto materialize(ConstantId id, Exprs& exprs) const -> ExprId {
        auto const row{id.value()};
        assert(row < kinds_.size());
        auto const form{root_forms_[row]};
        auto const index{payload_indices_[row]};

        switch (kinds_[row]) {
            case ExprKind::IntegerLiteral:
                return exprs.add_integer(form, integers_[index]);
            case ExprKind::Float32Literal:
                return exprs.add_float32(form, float32_values_[index]);
            case ExprKind::Float64Literal:
                return exprs.add_float64(form, float64_values_[index]);
            case ExprKind::BooleanLiteral:
                return exprs.add_boolean(form, booleans_[index]);
            case ExprKind::StringLiteral:
                return exprs.add_string(form, strings_[index]);
            case ExprKind::Syntax:
                return exprs.add_syntax(form, quoted_forms_[index]);
            case ExprKind::BuiltinFunction:
                return exprs.add_builtin_function(form, builtin_functions_[index]);
            default:
                std::unreachable();
        }
    }

  private:
    std::vector<ExprKind> kinds_;
    std::vector<FormId> root_forms_;
    std::vector<std::uint32_t> payload_indices_;

    std::vector<SignedMagnitude> integers_;
    std::vector<float> float32_values_;
    std::vector<double> float64_values_;
    std::vector<std::uint8_t> booleans_;
    std::vector<StringId> strings_;
    std::vector<FormId> quoted_forms_;
    std::vector<BuiltinFunction> builtin_functions_;
};
}
