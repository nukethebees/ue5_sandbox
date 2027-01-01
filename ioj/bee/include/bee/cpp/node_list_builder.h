#pragma once

#include <bee/cpp/node_id.h>
#include <bee/cpp/nodes.h>

#include <initializer_list>
#include <span>

namespace bee::cpp {

class NodeListBuilder {
  public:
    auto add(NodeId value) -> NodeListBuilder&;
    // Consume ranges immediately. Braced groups preserve construction order and borrow their nodes.
    auto append(std::span<NodeId const> values) -> NodeListBuilder&;
    auto append(std::initializer_list<std::span<NodeId const>> groups) -> NodeListBuilder&;
    auto build() -> Nodes;

  private:
    Nodes nodes_;
};

} // namespace bee::cpp
