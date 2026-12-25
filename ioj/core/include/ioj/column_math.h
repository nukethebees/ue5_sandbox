#pragma once

namespace ioj {
template <typename View>
concept VectorColumns = requires(View const& view) {
    view.xs();
    view.ys();
    view.zs();
    view.size();
};
}
