#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>

#include <cstddef>
#include <span>
#include <vector>

namespace lispb::cpp {

class CppFiles {
  public:
    auto add(CppFileDefinition const& definition) -> CppFileId;
    // Require a file belonging to this store. Zero denotes an absent file.
    auto index(CppFileId file) const -> std::size_t;
    auto nodes(CppFileId file) const -> std::span<NodeId const>;

    std::vector<StringId> path;

  private:
    std::vector<ioj::IndexSpan> nodes_;
    std::vector<NodeId> node_references_;
};

}
