#pragma once

#include <lispb/child_occurrences.h>
#include <lispb/schema_initializer.h>

namespace lispb {

class SemanticModel {
  public:
    InitializerValues initializers;
    ChildOccurrences children;
};

}
