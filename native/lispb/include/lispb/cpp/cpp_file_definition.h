#pragma once

#include <lispb/cpp/cpp_file_flags.h>
#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen {

struct CppFileDefinition {
    static constexpr CppFileFlags formatted_header{true, false, true};
    static constexpr CppFileFlags formatted_source{false, false, true};

    StringId path{};
    StringId source{};
    std::vector<NodeId> nodes;
    CppFileFlags flags{};
    std::vector<StringId> prologue;
    std::vector<StringId> epilogue;
};

}
