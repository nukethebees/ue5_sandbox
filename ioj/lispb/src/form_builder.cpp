#include <lispb/form_builder.h>

#include <cstdint>
#include <string>

namespace lispb {
FormBuilder::FormBuilder(SExprIR& ir, Expr head, std::initializer_list<Expr> positional)
    : ir_{ir} {
    header_.reserve(static_cast<std::uint32_t>(positional.size() + 1));
    header_.push_back(head);
    for (auto const value : positional) {
        header_.push_back(value);
    }
}

auto FormBuilder::field(std::string_view key, Expr value) -> FormBuilder& {
    rows_.push_back({children_.size(), 2});
    children_.push_back(ir_.atom(":" + std::string{key}));
    children_.push_back(value);

    return *this;
}

auto FormBuilder::add(Expr child) -> FormBuilder& {
    rows_.push_back({children_.size(), 1});
    children_.push_back(child);

    return *this;
}

auto FormBuilder::build() -> Expr {
    return ir_.save_list(header_.view(), children_.view(), rows_.view());
}

}
