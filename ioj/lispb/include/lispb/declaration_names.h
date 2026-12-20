#pragma once

#include <lispb/indices.h>
#include <lispb/semantic_indices.h>

#include <string>
#include <string_view>
#include <vector>

namespace lispb {

class TypeGraph;
class Strings;

auto generated_cpp_names(Strings& strings, TypeGraph const& graph, TypeId declaration)
    -> std::vector<StringId>;
auto pascal_case(std::string_view name) -> std::string;
auto snake_case(std::string_view name) -> std::string;

} // namespace lispb
