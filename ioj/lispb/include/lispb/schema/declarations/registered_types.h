#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_width.h>
#include <lispb/schema/declarations/external_scalar_id.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <vector>

namespace lispb {

namespace cpp {
class CppTypes;
}
class Declarations;

class RegisteredTypes {
  public:
    RegisteredTypes(cpp::CppTypes& types, Declarations& declaration_storage)
        : cpp_types{types}
        , declarations{declaration_storage} {}

    auto append(cpp::CppTypeId type, ExternalScalarId scalar = {}) -> RegisteredTypeId;
    auto index(RegisteredTypeId id) const -> std::uint32_t;
    auto add_integer(bool signedness,
                     PackedIntegerValue minimum,
                     PackedIntegerValue maximum,
                     BitWidth width,
                     SchemaRange<PackedNamedCodeId> codes) -> ExternalScalarId;
    static auto add_float_format(lispb::LanguageKeyword format) -> ExternalScalarId;
    // Require integer scalar metadata.
    auto integer_index(ExternalScalarId scalar) const -> std::uint32_t;
    static auto float_format(ExternalScalarId scalar) -> lispb::LanguageKeyword;

    cpp::CppTypes& cpp_types;
    Declarations& declarations;
    std::vector<cpp::CppTypeId> cpp_type;
    std::vector<ExternalScalarId> semantics;
    std::vector<SchemaInitializer> s7_defaults;
    std::vector<std::uint8_t> integer_signedness;
    std::vector<PackedIntegerValue> integer_minimums;
    std::vector<PackedIntegerValue> integer_maximums;
    std::vector<BitWidth> integer_widths;
    std::vector<SchemaRange<PackedNamedCodeId>> integer_codes;
};

}
