#include <lispb/schema/declarations/registered_types.h>

#include <lispb/schema/bit_width.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/external_scalar_kind.h>

#include <algorithm>
#include <cassert>
#include <cstddef>

namespace lispb {

auto RegisteredTypes::append(cpp::CppTypeId const type, ExternalScalarId const scalar)
    -> RegisteredTypeId {
    auto const id{RegisteredTypeId{static_cast<std::uint32_t>(cpp_type.size()) + 1}};
    cpp_type.push_back(type);
    semantics.push_back(scalar);
    s7_defaults.emplace_back();
    return id;
}
auto RegisteredTypes::index(RegisteredTypeId const id) const -> std::uint32_t {
    assert(id.value > 0 && id.value <= cpp_type.size());
    return id.value - 1;
}

auto RegisteredTypes::integer(IntegerDomainId domain) -> ExternalScalarId {
    assert(domain.value && domain.value - 1 <= ExternalScalarId::index_mask);
    return {static_cast<std::uint32_t>(ExternalScalarKind::integer)
                << ExternalScalarId::kind_shift |
            (domain.value - 1)};
}
auto RegisteredTypes::domain(ExternalScalarId scalar) -> IntegerDomainId {
    assert(scalar.kind() == ExternalScalarKind::integer);
    return IntegerDomainId{scalar.index() + 1};
}
auto RegisteredTypes::equivalent(ExternalScalarId lhs, ExternalScalarId rhs) const -> bool {
    if (lhs == rhs) {
        return true;
    }
    if (lhs.kind() != ExternalScalarKind::integer || rhs.kind() != ExternalScalarKind::integer) {
        return false;
    }
    auto const left{domain(lhs)};
    auto const right{domain(rhs)};
    auto const& values{declarations.integer_domains};
    auto const& codes{declarations.packed_named_codes};
    return values.signedness[left] == values.signedness[right] &&
           values.minimum_value[left] == values.minimum_value[right] &&
           values.maximum_value[left] == values.maximum_value[right] &&
           values.bit_width[left] == values.bit_width[right] &&
           std::ranges::equal(declarations.items(values.named_codes[left]),
                              declarations.items(values.named_codes[right]),
                              [&](auto a, auto b) {
                                  return codes.name[a] == codes.name[b] &&
                                         codes.value[a] == codes.value[b] &&
                                         codes.sentinel[a] == codes.sentinel[b];
                              });
}
auto RegisteredTypes::add_float_format(lispb::LanguageKeyword const format) -> ExternalScalarId {
    return {static_cast<std::uint32_t>(ExternalScalarKind::floating_point) << 24 |
            static_cast<std::uint32_t>(format)};
}
auto RegisteredTypes::float_format(ExternalScalarId const scalar) -> lispb::LanguageKeyword {
    assert(scalar.kind() == ExternalScalarKind::floating_point);
    return static_cast<lispb::LanguageKeyword>(scalar.index());
}

}
