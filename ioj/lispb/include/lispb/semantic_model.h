#pragma once

#include <lispb/child_occurrences.h>
#include <lispb/functions.h>
#include <lispb/packed_named_codes.h>
#include <lispb/schema_initializer.h>

namespace lispb {

class SemanticModel {
  public:
    InitializerValues initializers;
    ChildOccurrences children;
    Functions functions;
    PackedNamedCodes packed_named_codes;
};

}
