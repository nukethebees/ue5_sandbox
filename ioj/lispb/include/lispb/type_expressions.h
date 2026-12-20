#pragma once
#include <lispb/language_keyword.h>
#include <lispb/semantic_indices.h>

#include <cstdint>
#include <vector>

namespace lispb {
struct TypeExpression {
    TypeId type;
    LanguageKeyword form{LanguageKeyword::Value};
    std::uint8_t is_const{};

    auto by_value() const -> bool { return form == LanguageKeyword::Value; }
    auto plain() const -> bool { return by_value() && !is_const; }
};

class TypeExpressions {
    using IsConstx8 = std::uint8_t;

  public:
    void emplace_back() {
        if (types_.size() % 8 == 0) {
            is_const_.emplace_back();
        }
        types_.emplace_back();
        forms_.push_back(LanguageKeyword::Value);
    }

    void set(std::uint32_t row, TypeExpression expression) {
        types_[row] = expression.type;
        forms_[row] = expression.form;
        auto& flags{is_const_[row / 8]};
        auto const mask{1u << (row % 8)};
        flags = static_cast<IsConstx8>(expression.is_const ? flags | mask : flags & ~mask);
    }

    auto operator[](std::uint32_t row) const -> TypeExpression {
        auto const flag{(is_const_[row / 8] >> (row % 8)) & 1u};
        return {types_[row], forms_[row], static_cast<std::uint8_t>(flag)};
    }

    auto type(std::uint32_t row) const -> TypeId { return types_[row]; }

  private:
    std::vector<TypeId> types_;
    std::vector<LanguageKeyword> forms_;
    std::vector<IsConstx8> is_const_;
};
}
