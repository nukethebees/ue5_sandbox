#include "lowering_utils.h"

#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>

#include <cstddef>
#include <string>
#include <utility>

namespace lispb::cpp::detail {

auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes {
    Nodes result;
    auto const count{ctx.output.post_targets.size()};
    for (std::size_t index{}; index < count; ++index) {
        if (ctx.output.post_targets[index] == type) {
            result.push_back(ctx.ir.lines(2));
            result.push_back(ctx.ir.raw(ctx.output.post_fragments[index]));
        }
    }

    return result;
}

auto source_include(LoweringContext const& ctx, FileOptions const& settings) -> std::string {
    return module_include_path(ctx.text(settings.header));
}

auto lower_member_type(LoweringContext& ctx, ResolvedChildId member) -> CppTypeId {
    auto const& members{ctx.semantic.children};
    auto const element{ctx.resolve(members.type[member])};
    auto const count{members.count[member]};
    if (!count) {
        return element;
    }

    auto& types{ctx.ir.types};
    return types.template_type(types.standard_types().array,
                               {element, types.intern(std::to_string(*count))});
}

auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> Syntax {
    auto& ir{ctx.ir};
    auto const& values{ctx.semantic.initializers};
    auto const index{initializer.index};

    switch (initializer.kind) {
        case InitializerKind::absent:
            std::unreachable();
        case InitializerKind::integer: {
            auto const integer{values.integers[index]};
            if (integer.negative) {
                auto const value{packed_integer_as_signed(integer)};
                return ir.literal(*value);
            }

            if (integer.magnitude <= std::numeric_limits<int>::max()) {
                return ir.literal(static_cast<int>(integer.magnitude));
            }

            return ir.literal(integer.magnitude);
        }
        case InitializerKind::float32:
            return ir.literal(values.float32_values[index]);
        case InitializerKind::float64:
            if (ir.types.spelling(destination) == "float") {
                return ir.literal(static_cast<float>(values.float64_values[index]));
            }

            return ir.literal(values.float64_values[index]);
        case InitializerKind::boolean:
            return ir.literal(index != 0);
        case InitializerKind::string:
            return ir.string_literal(values.texts[index]);
        case InitializerKind::type_default:
            return ir.init_list({});
        case InitializerKind::target:
            return ir.authored_fragment(values.texts[index]);
    }

    std::unreachable();
}

} // namespace lispb::cpp::detail
