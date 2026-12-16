#pragma once

#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/source_span.h>

#include <cstdint>
#include <vector>

namespace lispb {
enum class InitializerKind : std::uint8_t {
    absent,
    integer,
    float32,
    float64,
    boolean,
    string,
    target,
    type_default
};

struct SchemaInitializer {
    InitializerKind kind{};
    std::uint32_t index{};
    lispb::SourceSpan span{};
};

struct InitializerValues {
    std::vector<SignedMagnitude> integers;
    std::vector<float> float32_values;
    std::vector<double> float64_values;
    std::vector<StringId> texts;
};
}
