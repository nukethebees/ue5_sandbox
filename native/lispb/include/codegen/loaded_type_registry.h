#pragma once

#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/indices.h>

#include <vector>
namespace lispb::codegen {

struct LoadedTypeRegistry {
    TypeRegistry types;
    std::vector<sexpr::SourceFileId> sources;
};

}
