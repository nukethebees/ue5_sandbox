#include <lispb/cpp/node_list_builder.h>

#include <lispb/cpp/node_id.h>
#include <lispb/cpp/nodes.h>

#include <utility>

namespace lispb::cpp {

auto NodeListBuilder::add(NodeId value) -> NodeListBuilder& {
    nodes_.push_back(value);
    return *this;
}

auto NodeListBuilder::append(std::span<NodeId const> values) -> NodeListBuilder& {
    nodes_.insert(nodes_.end(), values.begin(), values.end());
    return *this;
}

auto NodeListBuilder::append(std::initializer_list<std::span<NodeId const>> groups)
    -> NodeListBuilder& {
    for (auto const values : groups) {
        append(values);
    }

    return *this;
}

auto NodeListBuilder::build() -> Nodes {
    return std::move(nodes_);
}

} // namespace lispb::cpp
