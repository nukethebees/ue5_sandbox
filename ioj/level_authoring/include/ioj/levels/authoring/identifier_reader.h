#pragma once

#include <ioj/levels/identifiers.h>
#include <ioj/require.h>
#include <ioj/s7/reader.h>

namespace ioj::s7 {
template <levels::Identifier Id>
struct TypeReader<Id> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> Id {
        auto value{read_symbol(ast, node)};
        if constexpr (!std::same_as<Id, levels::CampaignId>) {
            require(!value.empty(), "Symbol must not be empty");
        }
        return Id{std::move(value)};
    }
};

}
