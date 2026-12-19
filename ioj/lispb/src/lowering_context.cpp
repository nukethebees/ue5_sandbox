#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <string>

namespace lispb::cpp::detail {
namespace {
auto can_forward_declare(TypeId type) -> bool {
    using K = LanguageKeyword;
    auto const kind{type.kind()};
    return kind == K::table || kind == K::tagged_union || kind == K::integer_scalar ||
           kind == K::record;
}
}

auto LoweringContext::spelling(TypeId type) const -> std::string {
    return std::string{ir.types.spelling(output.representation(graph, type).type)};
}

auto LoweringContext::resolve(TypeExpression expression) -> CppTypeId {
    auto const target{expression.type};
    auto const owner{output.owner(graph, target)};
    if (owner != HeaderId{}) {
        if (expression.by_value() || !can_forward_declare(target)) {
            required.push_back(target);
        } else if (owner == header) {
            auto& forwards{output.headers[header.value].forwards};
            if (!std::ranges::contains(forwards, target)) {
                forwards.push_back(target);
            }
        }
    }

    return output.lower_type(graph, ir.types, expression, header);
}

auto LoweringContext::text(StringId value) const -> std::string {
    return std::string{ir.strings.view(value)};
}

}
