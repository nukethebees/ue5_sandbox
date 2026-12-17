#include <lispb/cpp/render_context.h>

namespace lispb::cpp {

auto RenderContext::indent() const -> RenderContext {
    auto result{*this};
    ++result.indent_level;

    return result;
}
}
