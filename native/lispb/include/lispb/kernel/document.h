#pragma once
#include <lispb/kernel/emissions.h>
#include <lispb/kernel/expanded_variants.h>
#include <lispb/kernel/expressions.h>
#include <lispb/kernel/modules.h>
#include <lispb/kernel/operands.h>
#include <lispb/kernel/operations.h>
#include <lispb/kernel/type_sets.h>
#include <lispb/kernel/variants.h>
#include <lispb/strings.h>

#include <string>
namespace lispb::kernel {
struct Document {
    explicit Document(lispb::Strings& owner)
        : strings{owner} {}
    lispb::Strings& strings;
    Expressions expressions;
    Operands operands;
    Variants variants;
    TypeSets type_sets;
    Operations operations;
    Emissions emissions;
    Modules modules;
    ExpandedVariants expanded_variants;

    auto text(lispb::StringId const id) const -> std::string {
        return std::string{strings.view(id)};
    }
    // Operands are appended contiguously while parsing their owning operation.
    auto operand_index(OperationId operation, OperandId operand) const -> std::size_t;
    void clear();
};
}
