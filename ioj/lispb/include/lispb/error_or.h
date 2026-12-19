#pragma once
#include <ioj/constrained_value.h>
#include <ioj/expected.h>

#include <lispb/indices.h>

#include <concepts>
#include <expected>
#include <optional>
#include <utility>

namespace lispb {
using ioj::err;
using ioj::ok;

inline constexpr auto failure_id_policy{ioj::ConstrainedValuePolicy{
    [](DiagnosticId const id) constexpr noexcept { return id != DiagnosticId{}; },
    "A failure must identify a recorded diagnostic"}};
using FailureId = ioj::ConstrainedValue<DiagnosticId, failure_id_policy>;
template <typename T>
using ErrorOr = std::expected<T, FailureId>;

namespace detail {

inline auto failure_of(DiagnosticId status) -> std::optional<FailureId> {
    return FailureId::try_make(status);
}

template <typename T>
auto failure_of(ErrorOr<T> const& result) -> std::optional<FailureId> {
    if (!result) {
        return result.error();
    }

    return {};
}

template <typename Result>
auto propagate(FailureId failure) -> Result {
    if constexpr (std::same_as<Result, DiagnosticId>) {
        return failure.get();
    } else {
        return err<Result>(failure);
    }
}
}
}

#define RETURN_IF_ERROR(expression)                                                               \
    do {                                                                                          \
        if (auto const lispb_failure{::lispb::detail::failure_of((expression))}; lispb_failure) { \
            return ::lispb::detail::propagate<Result>(*lispb_failure);                            \
        }                                                                                         \
    } while (false)

#define ASSIGN_OR_RETURN(destination, expression) \
    do {                                          \
        auto lispb_result{(expression)};          \
        RETURN_IF_ERROR(lispb_result);            \
        (destination) = std::move(*lispb_result); \
    } while (false)
