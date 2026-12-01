#include <ioj/layout/access_set.hpp>

#include <algorithm>
#include <utility>

namespace ioj::layout {
AccessSet::AccessSet(std::initializer_list<FieldAccess> fields) {
    fields_.reserve(fields.size());
    for (auto const& field : fields) {
        add(field);
    }
}

auto AccessSet::contains(std::string_view name) const -> bool {
    return std::ranges::contains(fields_, name, &FieldAccess::name);
}

void AccessSet::add(FieldAccess field) {
    auto const position{std::ranges::lower_bound(fields_, field.name, {}, &FieldAccess::name)};
    if (position == fields_.end() || position->name != field.name) {
        fields_.insert(position, std::move(field));
    }
}

void AccessSet::rename(std::string_view before, std::string_view after) {
    auto const found{std::ranges::find(fields_, before, &FieldAccess::name)};
    if (found != fields_.end()) {
        FieldAccess replacement{std::string{after}, found->operation};
        fields_.erase(found);
        add(std::move(replacement));
    }
}

void AccessSet::erase(std::string_view name) {
    auto const found{std::ranges::find(fields_, name, &FieldAccess::name)};
    if (found != fields_.end()) {
        fields_.erase(found);
    }
}

void AccessSet::set_operation(AccessOperation operation) {
    for (auto& field : fields_) {
        field.operation = operation;
    }
}
}
