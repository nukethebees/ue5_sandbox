#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_file_flags.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>

#include <cstddef>
#include <initializer_list>
#include <span>
#include <vector>

namespace lispb::cpp {

class CppFiles {
  public:
    auto add(CppFileDefinition const& definition) -> CppFileId;
    // Require a file belonging to this store. Zero denotes an absent file.
    auto index(CppFileId file) const -> std::size_t;
    auto nodes(CppFileId file) const -> std::span<NodeId const>;
    auto prologue(CppFileId file) const -> std::span<StringId const>;
    auto epilogue(CppFileId file) const -> std::span<StringId const>;
    // Require input spans from outside this store; mutations invalidate returned spans.
    void set_nodes(CppFileId file, std::span<NodeId const> nodes);
    void set_nodes(CppFileId file, std::initializer_list<NodeId> nodes) {
        set_nodes(file, std::span<NodeId const>{nodes});
    }

    std::vector<StringId> path;
    std::vector<StringId> source;
    std::vector<CppFileFlags> flags;

  private:
    auto save_nodes(std::span<NodeId const> nodes) -> ioj::IndexSpan;
    auto save_text(std::span<StringId const> text) -> ioj::IndexSpan;
    auto text(ioj::IndexSpan range) const -> std::span<StringId const>;
    std::vector<ioj::IndexSpan> nodes_;
    std::vector<ioj::IndexSpan> prologue_;
    std::vector<ioj::IndexSpan> epilogue_;
    std::vector<NodeId> node_references_;
    std::vector<StringId> text_references_;
};

}
