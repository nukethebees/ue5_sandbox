#include <bee/cpp/node_list_builder.h>

#include <bee/cpp/node_id.h>
#include <bee/cpp/nodes.h>

#include <utility>

namespace bee::cpp {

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

} // namespace bee::cpp
