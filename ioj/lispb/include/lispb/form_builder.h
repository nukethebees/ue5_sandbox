#pragma once
#include <ioj/frame_array.h>
#include <ioj/index_span.h>

#include <lispb/expr.h>
#include <lispb/serialized.h>
#include <lispb/sexpr_ir.h>

#include <concepts>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace lispb {

class FormBuilder {
  public:
    auto field(std::string_view key, Expr value) -> FormBuilder&;
    template <std::integral T>
        requires (!std::same_as<T, bool>)
    auto field(std::string_view key, T value) -> FormBuilder& {
        return field(key, ir_.atom(value));
    }

    template <Serialized Key, typename Value>
    auto field(Key key, Value const& value) -> FormBuilder& {
        return field(to_serialized_string(key), value);
    }

    template <typename Key, typename Value, typename Projection = std::identity>
    auto optional_field(Key key, std::optional<Value> const& value, Projection project = {})
        -> FormBuilder& {
        if (value) {
            field(key, project(*value));
        }

        return *this;
    }

    auto add(Expr child) -> FormBuilder&;
    // Publish the collected rows; all resulting handles belong to this builder's IR.
    auto build() -> Expr;

  private:
    friend SExprIR;
    FormBuilder(SExprIR& ir, Expr head, std::initializer_list<Expr> positional);

    SExprIR& ir_;
    ioj::FrameArray<Expr> header_;
    ioj::FrameArray<Expr> children_;
    ioj::FrameArray<ioj::IndexSpan> rows_;
};

template <Serialized T>
auto SExprIR::form(T head, std::initializer_list<Expr> positional) -> FormBuilder {
    return form(to_serialized_string(head), positional);
}
}
