#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/cpp_type_part.h>
#include <lispb/cpp/cpp_type_shape.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/indices.h>

#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lispb {
class Strings;
}

namespace lispb::cpp {

class CppIR;
class CppRenderer;

class CppTypes {
  public:
    explicit CppTypes(Strings& strings);
    CppTypes(CppTypes const&) = delete;
    auto operator=(CppTypes const&) -> CppTypes& = delete;

    auto standard_types() const -> StandardTypes const& { return std; }

    // Reuse a complete metadata match; equal spellings alone never identify types.
    auto intern(std::string_view spelling, std::span<StringId const> dependencies = {})
        -> CppTypeId;
    auto intern(std::string_view spelling, std::initializer_list<std::string_view> dependencies)
        -> CppTypeId;
    template <std::same_as<StringId> Id>
    auto intern(std::string_view spelling, std::initializer_list<Id> dependencies) -> CppTypeId {
        return intern(spelling, std::span<StringId const>{dependencies});
    }

    // Resolve names from the enclosing scope unless a global origin is supplied.
    auto named(std::string_view spelling, std::span<StringId const> dependencies = {}) -> CppTypeId;
    auto named(std::string_view spelling, std::initializer_list<std::string_view> dependencies)
        -> CppTypeId;
    template <std::same_as<StringId> Id>
    auto named(std::string_view spelling, std::initializer_list<Id> dependencies) -> CppTypeId {
        return named(spelling, std::span<StringId const>{dependencies});
    }

    auto named(std::string_view spelling,
               NameOrigin origin,
               std::span<StringId const> dependencies = {}) -> CppTypeId;
    auto named(std::string_view spelling,
               NameOrigin origin,
               std::initializer_list<std::string_view> dependencies) -> CppTypeId;
    template <std::same_as<StringId> Id>
    auto named(std::string_view spelling, NameOrigin origin, std::initializer_list<Id> dependencies)
        -> CppTypeId {
        return named(spelling, origin, std::span<StringId const>{dependencies});
    }

    // Structure a simple qualified identifier at an authored type boundary; otherwise retain it
    // raw.
    auto reference(CppTypeId type) -> CppTypeId;
    // Require at most one of text/type in each part. Empty text is permitted.
    auto compose(std::span<CppTypePart const> parts) -> CppTypeId;
    auto compose(std::initializer_list<CppTypePart> parts) -> CppTypeId {
        return compose(std::span<CppTypePart const>{parts});
    }

    auto decorate(CppTypeId base, std::string_view prefix, std::string_view suffix) -> CppTypeId;
    auto nested_type(CppTypeId owner, std::string_view member) -> CppTypeId;
    auto nested_type(CppTypeId owner, StringId member) -> CppTypeId;
    auto template_type(CppTypeId primary, std::span<CppTypeId const> arguments) -> CppTypeId;
    auto template_type(CppTypeId primary, std::initializer_list<CppTypeId> arguments) -> CppTypeId {
        return template_type(primary, std::span<CppTypeId const>{arguments});
    }

    auto with_dependencies(CppTypeId base, std::span<StringId const> dependencies) -> CppTypeId;

    // Expression-dependent types have no spelling until rendered in their enclosing scope.
    auto spelling(CppTypeId type) const -> std::string_view;
    auto unqualified_type(CppTypeId type) const -> CppTypeId;
    auto integer_type(CppTypeId type) const -> IntegerType;
    auto spelling_id(CppTypeId type) const -> StringId;
    auto dependencies(CppTypeId type) const -> std::span<StringId const>;

  private:
    friend CppIR, CppRenderer;
    static auto intern_dependencies(Strings& strings,
                                    std::initializer_list<std::string_view> dependencies)
        -> std::vector<StringId>;
    auto decltype_type(Syntax operand, std::span<StringId const> dependencies) -> CppTypeId;
    auto template_type(Syntax expression, std::span<StringId const> dependencies) -> CppTypeId;
    void initialise_standard_types();
    auto compose(std::span<CppTypePart const> parts,
                 CppTypeId initializer_element_type,
                 CppTypeId unqualified_type = {}) -> CppTypeId;
    auto append(StringId spelling, std::span<StringId const> dependencies, CppTypeShape shape)
        -> CppTypeId;
    auto find(StringId spelling, std::span<StringId const> dependencies, CppTypeShape shape) const
        -> std::optional<CppTypeId>;
    auto intern_shape(std::string_view spelling,
                      std::span<StringId const> dependencies,
                      CppTypeShape shape) -> CppTypeId;

    Strings& strings_;
    std::vector<StringId> spellings_;
    std::vector<CppTypeShape> shapes_;
    std::vector<StringId> name_components_;
    std::vector<CppTypePart> parts_;
    std::vector<ioj::IndexSpan> dependencies_;
    std::vector<StringId> dependency_uses_;
    std::unordered_multimap<std::uint32_t, CppTypeId> types_by_spelling_;

  public:
    StandardTypes std;
};

} // namespace lispb::cpp
