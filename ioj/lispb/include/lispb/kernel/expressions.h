#pragma once

#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/expression_kind.h>
#include <lispb/kernel/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/source_span.h>

#include <cstddef>
#include <string_view>
#include <vector>
namespace lispb {
class Strings;
}

namespace lispb::kernel {

class Expressions {
  public:
    auto operand(ExpressionId id) const -> OperandId;
    auto integer(ExpressionId id) const -> lispb::SignedMagnitude;
    auto float32(ExpressionId id) const -> float;
    auto float64(ExpressionId id) const -> double;
    auto constant(ExpressionId id) const -> lispb::LanguageKeyword;
    auto operation(ExpressionId id) const -> lispb::LanguageKeyword;
    auto left(ExpressionId id) const -> ExpressionId;
    auto right(ExpressionId id) const -> ExpressionId;
    auto span(ExpressionId id) const -> lispb::SourceSpan;
    auto reference(OperandId operand, lispb::SourceSpan span) -> ExpressionId;
    auto literal(lispb::SignedMagnitude number, lispb::SourceSpan span) -> ExpressionId;
    auto literal(float number, lispb::SourceSpan span) -> ExpressionId;
    auto literal(double number, lispb::SourceSpan span) -> ExpressionId;
    auto constant(lispb::LanguageKeyword kind, lispb::SourceSpan span) -> ExpressionId;
    auto binary(lispb::LanguageKeyword operation,
                ExpressionId left,
                ExpressionId right,
                lispb::SourceSpan span) -> ExpressionId;
    void clear();
  private:
    static auto make_id(ExpressionKind kind, std::size_t index) -> ExpressionId;
    std::vector<OperandId> reference_operands_;
    std::vector<lispb::SourceSpan> reference_spans_;
    std::vector<lispb::SignedMagnitude> integers_;
    std::vector<lispb::SourceSpan> integer_spans_;
    std::vector<float> float32_values_;
    std::vector<lispb::SourceSpan> float32_spans_;
    std::vector<double> float64_values_;
    std::vector<lispb::SourceSpan> float64_spans_;
    std::vector<lispb::LanguageKeyword> constant_kinds_;
    std::vector<lispb::SourceSpan> constant_spans_;
    std::vector<lispb::LanguageKeyword> binary_operators_;
    std::vector<ExpressionId> binary_left_;
    std::vector<ExpressionId> binary_right_;
    std::vector<lispb::SourceSpan> binary_spans_;
};

}
