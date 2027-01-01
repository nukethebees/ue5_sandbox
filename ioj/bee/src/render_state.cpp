#include <bee/cpp/render_state.h>

namespace bee::cpp {
void RenderState::clear() {
    environments.clear();
    current = environments.global();
    node_environments.clear();
}
}
