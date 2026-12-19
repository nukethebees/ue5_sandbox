#pragma once

#include <ioj/constrained_value.h>
#include <ioj/s7/ast_result.h>

#include <optional>
#include <string>
#include <string_view>

namespace ioj::s7 {
namespace constraints {
template <typename T, typename Predicate>
auto satisfies(T const& value, Predicate predicate) -> bool {
    if constexpr (requires {
                      T::is_valid_value(value.value());
                      value.raw_value();
                  }) {
        return predicate(value.value());
    } else {
        return predicate(value);
    }
}
template <typename T, ConstrainedValuePolicy Policy, typename Predicate>
auto satisfies(ConstrainedValue<T, Policy> const& value, Predicate predicate) -> bool {
    return predicate(value.ref());
}
template <typename T, typename Predicate>
auto satisfies(std::optional<T> const& value, Predicate predicate) -> bool {
    return !value || satisfies(*value, predicate);
}
}

template <typename Predicate>
struct FieldConstraint {
    template <typename T>
    auto operator()(T const& value) const -> bool {
        return constraints::satisfies(value, predicate);
    }

    template <typename T>
    void validate(T const& value, std::string_view path, AstDiagnostics& errors) const {
        if (!(*this)(value)) {
            errors.push_back(
                {AstErrorCode::InvalidNumber, std::string{path}, std::string{message}});
        }
    }

    Predicate predicate;
    std::string_view message;
};
}
