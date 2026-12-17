#include <lispb/schema/declarations/semantic_relation_schemas.h>

#include <cassert>

namespace lispb {

auto SemanticRelationSchemas::append() -> SemanticRelationId {
    auto const index{static_cast<std::uint32_t>(kind.size())};
    kind.push_back(lispb::LanguageKeyword::references);
    target.push_back({});
    unit.push_back({});

    return SemanticRelationId{index + 1};
}

}
