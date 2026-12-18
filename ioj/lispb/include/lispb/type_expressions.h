#pragma once
#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>

#include <cstdint>
#include <vector>

namespace lispb {
struct TypeExpression {
    TypeId type;
    LanguageKeyword form{LanguageKeyword::value};
    std::uint8_t is_const{};

    auto by_value() const -> bool { return form == LanguageKeyword::value; }
    auto plain() const -> bool { return by_value() && !is_const; }
};

template <typename Indexing>
class TypeExpressions {
    using Id = typename Indexing::id_type;
    using IsConstx8 = std::uint8_t;

  public:
    void emplace_back() {
        if (types_.size() % 8 == 0) {
            is_const_.emplace_back();
        }
        types_.emplace_back();
        forms_.push_back(LanguageKeyword::value);
    }

    void set(Id id, TypeExpression expression) {
        types_[id] = expression.type;
        forms_[id] = expression.form;
        auto const index{Indexing::offset(id)};
        auto& flags{is_const_[index / 8]};
        auto const mask{1u << (index % 8)};
        flags = static_cast<IsConstx8>(expression.is_const ? flags | mask : flags & ~mask);
    }

    auto operator[](Id id) const -> TypeExpression {
        auto const index{Indexing::offset(id)};
        auto const flag{(is_const_[index / 8] >> (index % 8)) & 1u};
        return {types_[id], forms_[id], static_cast<std::uint8_t>(flag)};
    }

    auto type(Id id) const -> TypeId { return types_[id]; }

  private:
    IndexedColumn<TypeId, Indexing> types_;
    IndexedColumn<LanguageKeyword, Indexing> forms_;
    std::vector<IsConstx8> is_const_;
};
}
