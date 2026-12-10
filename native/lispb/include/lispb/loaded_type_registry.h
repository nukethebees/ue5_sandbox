#pragma once

#include <lispb/schema/declarations/type_registry.h>
#include <lispb/syntax/indices.h>

#include <vector>
namespace lispb::codegen {

struct LoadedTypeRegistry {
    TypeRegistry types;
    std::vector<lispb::SourceFileId> sources;
};

}
