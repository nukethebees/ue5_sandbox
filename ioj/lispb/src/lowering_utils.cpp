#include "lowering_utils.h"

#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/nodes.h>
#include <lispb/type_id.h>

#include <cstdint>

namespace lispb::cpp::detail {

auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes {
    Nodes result;
    auto const count{ctx.output.post_targets.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        if (ctx.output.post_targets[index] == type) {
            result.push_back(ctx.ir.raw(ctx.output.post_fragments[index]));
        }
    }

    return result;
}

} // namespace lispb::cpp::detail
