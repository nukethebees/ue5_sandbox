#pragma once

#include <lispb/cpp/function_implementation_kind.h>
#include <lispb/cpp/member_initializers.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <span>
#include <vector>

namespace lispb::cpp {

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
