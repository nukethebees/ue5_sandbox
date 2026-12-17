#pragma once
#include <ioj/constrained_value.h>

#include <lispb/indices.h>

#include <expected>
namespace lispb {
inline constexpr auto failure_id_policy{ioj::ConstrainedValuePolicy{
    [](DiagnosticId const id) constexpr noexcept { return id.value != 0; },
    "A failure must identify a recorded diagnostic"}};
using FailureId = ioj::ConstrainedValue<DiagnosticId, failure_id_policy>;
template <typename T>
using ErrorOr = std::expected<T, FailureId>;
}
