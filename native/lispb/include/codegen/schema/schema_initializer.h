#pragma once

#include <codegen/sexpr/source_span.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <vector>

namespace lispb::codegen {
enum class InitializerKind : std::uint8_t {
    absent,
    integer,
    single,
    floating,
    boolean,
    string,
    target
};

struct SchemaInitializer {
    InitializerKind kind{};
    std::uint32_t index{};
    sexpr::SourceSpan span{};
};

struct InitializerValues {
    std::vector<SignedMagnitude> integers;
    std::vector<float> singles;
    std::vector<double> floats;
    std::vector<StringId> texts;
};
}
