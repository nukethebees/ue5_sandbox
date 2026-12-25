#include <lispb/declaration_names.h>

#include <ioj/ascii.h>

#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
auto pascal_case(std::string_view name) -> std::string {
    std::string result;
    result.reserve(name.size());
    bool initial{true};
    for (auto const character : name) {
        if (character == '-') {
            initial = true;
        } else {
            result += initial ? ioj::toupper(character) : character;
            initial = false;
        }
    }

    return result;
}

auto snake_case(std::string_view name) -> std::string {
    std::string result{name};
    std::ranges::replace(result, '-', '_');
    return result;
}

auto generated_cpp_names(Strings& strings, TypeGraph const& graph, TypeId declaration)
    -> std::vector<StringId> {
    auto const id{strings.intern(pascal_case(strings.view(graph.name(declaration))))};

    switch (declaration.kind()) {
        case TypeKind::Enumeration:
        case TypeKind::EnumArray:
        case TypeKind::Record:
        case TypeKind::TaggedUnion:
        case TypeKind::IntegerScalar:
        case TypeKind::Table:
            return {id};
        default:
            return {};
    }
}

}
