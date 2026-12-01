#pragma once

#include <ioj/layout/analyzer/access_operation.hpp>

#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ioj::layout {

struct FieldAccess {
    auto operator==(FieldAccess const&) const -> bool = default;

    std::string name;
    AccessOperation operation;
};

class AccessSet {
  public:
    AccessSet() = default;
    AccessSet(std::initializer_list<FieldAccess> fields);

    auto operator==(AccessSet const&) const -> bool = default;

    auto fields() const -> std::span<FieldAccess const> { return fields_; }
    auto contains(std::string_view name) const -> bool;
    void add(FieldAccess field);
    void rename(std::string_view before, std::string_view after);
    void erase(std::string_view name);
    void set_operation(AccessOperation operation);

  private:
    std::vector<FieldAccess> fields_;
};

}
