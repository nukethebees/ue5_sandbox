#include "reference_evaluator.h"

#include "lowering.h"

#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/expression_kind.h>
#include <lispb/language_keyword.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb::kernel {
namespace {

template <typename T>
auto fixture_value(std::size_t const operand_index, std::size_t const element_index) -> T {
    if constexpr (std::is_same_v<T, std::uint32_t>) {
        constexpr std::array<std::uint32_t, 7> values{1, 2, 3, 4, 5, 6, 7};
        return values[(operand_index * 3 + element_index * 5) % values.size()];
    } else if constexpr (std::is_same_v<T, std::int32_t>) {
        constexpr std::array<std::int32_t, 8> values{1, -2, 3, -4, 5, -6, 7, -8};
        return values[(operand_index * 3 + element_index * 5) % values.size()];
    } else {
        constexpr std::array<double, 12> values{
            1.0, -2.0, 0.25, -0.5, 3.0, -4.0, 1.0e10, -1.0e10, 1.0e-10, -1.0e-10, 7.0, -8.0};
        return static_cast<T>(values[(operand_index * 3 + element_index * 5) % values.size()]);
    }
}

template <typename T>
auto apply_integral(lispb::LanguageKeyword const operation, T const lhs, T const rhs) -> T {
    if (operation == lispb::LanguageKeyword::divide) {
        if (rhs == 0) {
            throw std::invalid_argument{"generated reference fixture divides an integer by zero"};
        }
        if constexpr (std::is_signed_v<T>) {
            if (lhs == std::numeric_limits<T>::min() && rhs == T{-1}) {
                throw std::invalid_argument{
                    "generated reference fixture overflows signed division"};
            }
        }
        return static_cast<T>(lhs / rhs);
    }

    if constexpr (std::is_unsigned_v<T>) {
        if (operation == lispb::LanguageKeyword::add) {
            return static_cast<T>(lhs + rhs);
        }
        if (operation == lispb::LanguageKeyword::subtract) {
            return static_cast<T>(lhs - rhs);
        }
        return static_cast<T>(lhs * rhs);
    } else {
        std::int64_t result{};
        if (operation == lispb::LanguageKeyword::add) {
            result = static_cast<std::int64_t>(lhs) + static_cast<std::int64_t>(rhs);
        } else if (operation == lispb::LanguageKeyword::subtract) {
            result = static_cast<std::int64_t>(lhs) - static_cast<std::int64_t>(rhs);
        } else {
            result = static_cast<std::int64_t>(lhs) * static_cast<std::int64_t>(rhs);
        }
        if (result < std::numeric_limits<T>::min() || result > std::numeric_limits<T>::max()) {
            throw std::invalid_argument{"generated reference fixture overflows signed arithmetic"};
        }
        return static_cast<T>(result);
    }
}

template <typename T>
auto evaluate(ExpressionId const expression,
              Document const& document,
              ExpandedVariantId const id,
              std::size_t const element_index) -> T {
    auto const& expanded{document.expanded_variants};
    if (expression.kind() == ExpressionKind::integer) {
        auto const value{document.expressions.integer(expression)};
        if constexpr (std::is_integral_v<T>) {
            return value.negative ? static_cast<T>(-static_cast<std::int64_t>(value.magnitude))
                                  : static_cast<T>(value.magnitude);
        }
        auto const magnitude{static_cast<T>(value.magnitude)};
        return value.negative ? -magnitude : magnitude;
    }
    if (expression.kind() == ExpressionKind::float32) {
        return static_cast<T>(document.expressions.float32(expression));
    }
    if (expression.kind() == ExpressionKind::float64) {
        return static_cast<T>(document.expressions.float64(expression));
    }
    if (expression.kind() == ExpressionKind::reference) {
        auto const operand_index{document.operand_index(expanded.operation(id),
                                                        document.expressions.operand(expression))};
        auto const value_index{expanded.storage(id)[operand_index] == lispb::LanguageKeyword::array
                                   ? element_index
                                   : std::size_t{0}};
        return fixture_value<T>(operand_index, value_index);
    }
    if (expression.kind() == ExpressionKind::constant) {
        if constexpr (std::is_floating_point_v<T>) {
            if (document.expressions.constant(expression) == lispb::LanguageKeyword::nan) {
                return std::numeric_limits<T>::quiet_NaN();
            }
            if (document.expressions.constant(expression) == lispb::LanguageKeyword::infinity) {
                return std::numeric_limits<T>::infinity();
            }
            return -std::numeric_limits<T>::infinity();
        } else {
            throw std::logic_error{"integral kernel expression contains a named constant"};
        }
    }

    auto const lhs{evaluate<T>(document.expressions.left(expression), document, id, element_index)};
    auto const rhs{
        evaluate<T>(document.expressions.right(expression), document, id, element_index)};
    if constexpr (std::is_integral_v<T>) {
        return apply_integral(document.expressions.operation(expression), lhs, rhs);
    } else {
        if (document.expressions.operation(expression) == lispb::LanguageKeyword::add) {
            return static_cast<T>(lhs + rhs);
        }
        if (document.expressions.operation(expression) == lispb::LanguageKeyword::subtract) {
            return static_cast<T>(lhs - rhs);
        }
        if (document.expressions.operation(expression) == lispb::LanguageKeyword::multiply) {
            return static_cast<T>(lhs * rhs);
        }
        return static_cast<T>(lhs / rhs);
    }
}

template <typename T>
auto make_typed_fixture(Document const& document,
                        ExpandedVariantId const id,
                        std::size_t const count) -> ReferenceFixture {
    auto const& expanded{document.expanded_variants};
    ReferenceFixture result;
    for (std::size_t operand_index{};
         operand_index < document.operations.operands(expanded.operation(id)).size();
         ++operand_index) {
        auto const value_count{expanded.storage(id)[operand_index] == lispb::LanguageKeyword::array
                                   ? count
                                   : std::size_t{1}};
        auto& values{result.operands.emplace_back()};
        values.reserve(value_count);
        for (std::size_t element_index{}; element_index < value_count; ++element_index) {
            values.push_back(fixture_value<T>(operand_index, element_index));
        }
    }

    result.expected.reserve(count);
    for (std::size_t element_index{}; element_index < count; ++element_index) {
        auto const value{evaluate<T>(
            document.operations.expression(expanded.operation(id)), document, id, element_index)};
        result.expected.push_back(std::isnan(value) ? std::numeric_limits<double>::quiet_NaN()
                                                    : value);
    }
    return result;
}

}

auto make_reference_fixture(Document const& document,
                            ExpandedVariantId const id,
                            std::size_t const count) -> ReferenceFixture {
    auto const& expanded{document.expanded_variants};
    if (expanded.type(id) == lispb::LanguageKeyword::int32) {
        return make_typed_fixture<std::int32_t>(document, id, count);
    }
    if (expanded.type(id) == lispb::LanguageKeyword::uint32) {
        return make_typed_fixture<std::uint32_t>(document, id, count);
    }
    if (expanded.type(id) == lispb::LanguageKeyword::float_) {
        return make_typed_fixture<float>(document, id, count);
    }
    if (expanded.type(id) == lispb::LanguageKeyword::double_) {
        return make_typed_fixture<double>(document, id, count);
    }
    std::unreachable();
}

}
