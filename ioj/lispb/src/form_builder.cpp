#include <lispb/form_builder.h>

#include <cstdint>
#include <string>

namespace lispb {
FormBuilder::FormBuilder(SExprIR& ir, Expr head, std::initializer_list<Expr> positional)
    : ir_{ir} {
    header_.reserve(static_cast<std::uint32_t>(positional.size() + 1));
    header_.add(head);
    for (auto const value : positional) {
        header_.add(value);
    }
}

auto FormBuilder::field(std::string_view key, Expr value) -> FormBuilder& {
    rows_.add({children_.num(), 2});
    children_.add(ir_.atom(":" + std::string{key}));
    children_.add(value);

    return *this;
}

auto FormBuilder::add(Expr child) -> FormBuilder& {
    rows_.add({children_.num(), 1});
    children_.add(child);

    return *this;
}

auto FormBuilder::build() -> Expr {
    return ir_.save_list(header_.view(), children_.view(), rows_.view());
}

}
