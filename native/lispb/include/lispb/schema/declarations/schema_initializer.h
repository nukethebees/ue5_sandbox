#pragma once

#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/source_span.h>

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
    lispb::SourceSpan span{};
};

struct InitializerValues {
    std::vector<SignedMagnitude> integers;
    std::vector<float> singles;
    std::vector<double> floats;
    std::vector<StringId> texts;
};
}
