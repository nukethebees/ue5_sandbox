#include <lispb/cpp/cpp_files.h>

#include <lispb/cpp/range_storage.h>

#include <cassert>
#include <cstdint>

namespace lispb::cpp {

auto CppFiles::add(CppFileDefinition const& definition) -> CppFileId {
    auto const result{CppFileId{static_cast<std::uint32_t>(path.size() + 1)}};
    path.push_back(definition.path);
    nodes_.push_back(ir::save_range(node_references_, std::span{definition.nodes}));

    return result;
}

auto CppFiles::index(CppFileId file) const -> std::size_t {
    assert(file.value != 0 && file.value <= path.size());
    return file.value - 1;
}

auto CppFiles::nodes(CppFileId file) const -> std::span<NodeId const> {
    return ir::range_values(node_references_, nodes_[index(file)]);
}

}
