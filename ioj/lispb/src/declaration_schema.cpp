#include <lispb/declaration_schema.h>

#include <ioj/ascii.h>

#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <set>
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
        case LanguageKeyword::Enum: {
            auto const& enums{graph.enums};
            auto const row{declaration.index()};
            auto const prefix{snake_case(strings.view(graph.name(declaration)))};
            std::vector<StringId> names{id, strings.intern(name + "Underlying")};
            if (std::ranges::contains(enums.helpers[row], LanguageKeyword::TryParseSerialized)) {
                names.push_back(strings.intern("try_parse_serialized_" + prefix));
            }

            std::set<StringId> groups;
            for (auto item : enums.values(declaration)) {
                for (auto group : enums.enumerator_groups[item]) {
                    if (!groups.insert(group).second) {
                        continue;
                    }

                    auto const base{prefix + "_" + snake_case(strings.view(group))};
                    names.push_back(strings.intern(base + "_values"));
                    if (std::ranges::contains(enums.contiguous_groups[row], group)) {
                        names.push_back(strings.intern(base + "_range"));
                    }
                }
            }

            return names;
        }
        case LanguageKeyword::EnumArray:
        case LanguageKeyword::Record:
        case LanguageKeyword::TaggedUnion:
        case LanguageKeyword::IntegerScalar:
            return {id};
        case LanguageKeyword::Table:
            return soa_generated_cpp_names(strings, graph, declaration);
        default:
            return {};
    }
}

}
