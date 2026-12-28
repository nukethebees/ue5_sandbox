#include <ioj/settings/simulation_constraints.h>
#include <ioj/sim/entities/health_type.h>

#include <concepts>
#include <cstdint>
#include <type_traits>

namespace ioj::settings::tests {
static_assert(PositiveHealth{5000}.get().value() == 5000);
static_assert(PositiveHealth{5000} == PositiveHealth{sim::Health{5000}});

static_assert(!std::convertible_to<std::int32_t, PositiveHealth>);
static_assert(!std::constructible_from<PositiveHealth, std::uint32_t>);
static_assert(!std::constructible_from<PositiveHealth, std::int64_t>);
static_assert(!std::constructible_from<PositiveHealth, float>);

template <std::int32_t Value>
concept ValidHealthLiteral = requires {
    typename std::integral_constant<std::int32_t, PositiveHealth{Value}.get().value()>;
};

static_assert(ValidHealthLiteral<1>);
static_assert(!ValidHealthLiteral<0>);
static_assert(!ValidHealthLiteral<-1>);
}
