#include <lispb/declaration_schema.h>

#include <ioj/ascii.h>

#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
namespace {

auto soa_generated_cpp_names(Strings& strings, TypeGraph const& graph, TypeId schema)
    -> std::vector<StringId> {
    auto const scope{snake_case(strings.view(graph.name(schema)))};
    std::vector<StringId> result{strings.intern(scope)};

    for (auto const name : {"Schema",
                            "Layout",
                            "CompactView",
                            "CompactConstView",
                            "Columns",
                            "Pointers",
                            "View",
                            "ConstView"}) {
        result.push_back(strings.intern(std::format("{}::{}", scope, name)));
    }

    result.push_back(strings.intern(pascal_case(strings.view(graph.name(schema)))));

    return result;
}

} // namespace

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
    auto const name{pascal_case(strings.view(graph.name(declaration)))};
    auto const id{strings.intern(name)};

    switch (declaration.kind()) {
        case LanguageKeyword::enum_:
            return {id, strings.intern(name + "Underlying")};
        case LanguageKeyword::enum_array:
        case LanguageKeyword::record:
        case LanguageKeyword::tagged_union:
        case LanguageKeyword::integer_scalar:
            return {id};
        case LanguageKeyword::table:
            return soa_generated_cpp_names(strings, graph, declaration);
        default:
            return {};
    }
}

}
