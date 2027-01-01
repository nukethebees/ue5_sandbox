#pragma once

#include <bee/cpp/function_implementation_kind.h>
#include <bee/cpp/member_initializers.h>
#include <bee/cpp/node_id.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

#include <span>
#include <vector>

namespace bee::cpp {

struct FunctionImplementation {
    FunctionImplementationKind kind{FunctionImplementationKind::body};
    std::vector<NodeId> body;
    std::span<MemberInitializer const> initializers;
};

struct FunctionImplementationView {
    FunctionImplementationKind kind{FunctionImplementationKind::body};
    std::span<NodeId const> body;
    std::span<StringId const> initializer_members;
    std::span<Syntax const> initializer_values;
};

}
