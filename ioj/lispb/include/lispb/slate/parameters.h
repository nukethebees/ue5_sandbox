#pragma once

#include <lispb/indices.h>
#include <lispb/slate/parameter_kind.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Parameters {
    std::vector<ParameterKind> kinds;
    std::vector<lispb::StringId> names;
    std::vector<lispb::SourceSpan> spans;
};

}
