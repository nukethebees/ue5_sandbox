#include <lispb/cpp/cpp_types.h>

#include <ioj/index_span.h>

#include <lispb/cpp/indices.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/indices.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {

CppTypes::CppTypes(Strings& strings)
    : strings_{strings} {
    initialise_standard_types();
}

void CppTypes::initialise_standard_types() {
    auto library = [&](std::string_view name, std::string_view header) {
        return named(name, NameOrigin::global, {header});
    };

    std = {
        .u8 = library("std::uint8_t", "cstdint"),
        .u16 = library("std::uint16_t", "cstdint"),
        .u32 = library("std::uint32_t", "cstdint"),
        .u64 = library("std::uint64_t", "cstdint"),
        .i8 = library("std::int8_t", "cstdint"),
        .i16 = library("std::int16_t", "cstdint"),
        .i32 = library("std::int32_t", "cstdint"),
        .i64 = library("std::int64_t", "cstdint"),
        .f32 = intern("float"),
        .f64 = intern("double"),
        .bool_ = intern("bool"),
        .void_ = intern("void"),
        .char_ = intern("char"),
        .unsigned_char = intern("unsigned char"),
        .size_t = library("std::size_t", "cstddef"),
        .string_view = library("std::string_view", "string_view"),
        .array = library("std::array", "array"),
        .optional = library("std::optional", "optional"),
        .numeric_limits = library("std::numeric_limits", "limits"),
        .to_underlying = library("std::to_underlying", "utility"),
        .unreachable = library("std::unreachable", "utility"),
        .nullopt = library("std::nullopt", "optional"),
    };
}

auto CppTypes::append(StringId const spelling,
                      std::span<StringId const> const dependencies,
                      CppTypeShape const shape) -> CppTypeId {
    assert(spellings_.size() < std::numeric_limits<std::uint32_t>::max());
    assert(dependency_uses_.size() + dependencies.size() <=
           std::numeric_limits<std::uint32_t>::max());

    ioj::IndexSpan range{};
    if (!dependencies.empty()) {
        range = {static_cast<std::uint32_t>(dependency_uses_.size()),
                 static_cast<std::uint32_t>(dependencies.size())};

        auto const begin{dependency_uses_.data()};
        auto const end{begin + dependency_uses_.size()};
        auto const within_store{!dependency_uses_.empty() &&
                                !std::less<StringId const*>{}(dependencies.data(), begin) &&
                                std::less<StringId const*>{}(dependencies.data(), end)};
        if (within_store) {
            auto const offset{static_cast<std::size_t>(dependencies.data() - begin)};
            dependency_uses_.resize(dependency_uses_.size() + dependencies.size());
            std::copy_n(dependency_uses_.data() + offset,
                        range.count,
                        dependency_uses_.data() + range.offset);
        } else {
            dependency_uses_.insert(
                dependency_uses_.end(), dependencies.begin(), dependencies.end());
        }
    }

    auto const result{CppTypeId{static_cast<std::uint32_t>(spellings_.size())}};
    spellings_.push_back(spelling);
    shapes_.push_back(shape);
    dependencies_.push_back(range);
    types_by_spelling_.emplace(spelling.value, result);

    return result;
}

auto CppTypes::find(StringId const spelling,
                    std::span<StringId const> const dependencies,
                    CppTypeShape const shape) const -> std::optional<CppTypeId> {
    auto const [begin, end]{types_by_spelling_.equal_range(spelling.value)};

    for (auto current{begin}; current != end; ++current) {
        auto const candidate{current->second};
        auto const candidate_shape{shapes_[candidate.value]};
        if (candidate_shape.form != shape.form || candidate_shape.origin != shape.origin ||
            candidate_shape.operand != shape.operand || candidate_shape.owner != shape.owner ||
            candidate_shape.member != shape.member ||
            candidate_shape.initializer_element_type != shape.initializer_element_type ||
            candidate_shape.unqualified_type != shape.unqualified_type ||
            (shape.form == CppTypeForm::composed &&
             !std::ranges::equal(std::span{parts_}.subspan(shape.parts.offset, shape.parts.count),
                                 std::span{parts_}.subspan(candidate_shape.parts.offset,
                                                           candidate_shape.parts.count))) ||
            !std::ranges::equal(this->dependencies(candidate), dependencies)) {
            continue;
        }

        return candidate;
    }

    return std::nullopt;
}

auto CppTypes::intern_dependencies(Strings& strings,
                                   std::initializer_list<std::string_view> dependencies)
    -> std::vector<StringId> {
    if (dependencies.size() == 0) {
        return {};
    }
    if (dependencies.size() == 1) {
        return {strings.intern(*dependencies.begin())};
    }

    // Inserting a header can invalidate later views into the same string store.
    std::vector<std::string> const headers{dependencies.begin(), dependencies.end()};
    std::vector<StringId> ids;
    ids.reserve(headers.size());
    for (auto const& header : headers) {
        ids.push_back(strings.intern(header));
    }

    return ids;
}

auto CppTypes::intern(std::string_view const spelling, std::span<StringId const> const dependencies)
    -> CppTypeId {
    return intern_shape(spelling, dependencies, {});
}

auto CppTypes::intern(std::string_view const spelling,
                      std::initializer_list<std::string_view> dependencies) -> CppTypeId {
    std::string const name{spelling};
    auto const ids{intern_dependencies(strings_, dependencies)};
    return intern(name, ids);
}

auto CppTypes::intern_shape(std::string_view const spelling,
                            std::span<StringId const> const dependencies,
                            CppTypeShape const shape) -> CppTypeId {
    auto const name{strings_.intern(spelling)};
    if (auto const found{find(name, dependencies, shape)}) {
        return *found;
    }

    return append(name, dependencies, shape);
}

auto CppTypes::named(std::string_view const spelling, std::span<StringId const> const dependencies)
    -> CppTypeId {
    return named(spelling, NameOrigin::enclosing, dependencies);
}

auto CppTypes::named(std::string_view spelling,
                     std::initializer_list<std::string_view> dependencies) -> CppTypeId {
    return named(spelling, NameOrigin::enclosing, dependencies);
}

auto CppTypes::named(std::string_view const spelling,
                     NameOrigin const origin,
                     std::span<StringId const> const dependencies) -> CppTypeId {
    // Keep explicitly global references explicitly global.
    if (spelling.starts_with("::")) {
        return intern(spelling, dependencies);
    }

    std::string const name{spelling};
    CppTypeShape shape{.form = CppTypeForm::named,
                       .parts = {static_cast<std::uint32_t>(name_components_.size()), 0},
                       .origin = origin};
    std::size_t begin{};
    do {
        auto const separator{name.find("::", begin)};
        auto const end{separator == std::string::npos ? name.size() : separator};
        auto const component{std::string_view{name}.substr(begin, end - begin)};
        assert(!component.empty());
        assert(std::isalpha(static_cast<unsigned char>(component.front())) != 0 ||
               component.front() == '_');
        assert(std::ranges::all_of(component, [](unsigned char character) {
            return std::isalnum(character) != 0 || character == '_';
        }));
        name_components_.push_back(strings_.intern(component));
        ++shape.parts.count;

        if (separator == std::string::npos) {
            break;
        }

        begin = separator + 2;
    } while (true);
    auto const result{intern_shape(name, dependencies, shape)};
    if (shapes_[result.value].parts.offset != shape.parts.offset) {
        name_components_.resize(shape.parts.offset);
    }

    return result;
}

auto CppTypes::named(std::string_view spelling,
                     NameOrigin origin,
                     std::initializer_list<std::string_view> dependencies) -> CppTypeId {
    std::string const name{spelling};
    auto const ids{intern_dependencies(strings_, dependencies)};
    return named(name, origin, ids);
}

auto CppTypes::compose(std::span<CppTypePart const> const parts) -> CppTypeId {
    return compose(parts, {});
}

auto CppTypes::compose(std::span<CppTypePart const> const parts,
                       CppTypeId const initializer_element_type,
                       CppTypeId const unqualified_type) -> CppTypeId {
    assert(!parts.empty());

    std::string spelling;
    bool has_spelling{true};
    std::vector<StringId> dependencies;

    for (auto const part : parts) {
        assert(part.text.value == 0 || part.type == CppTypeId{});

        if (part.type != CppTypeId{}) {
            auto const part_spelling{this->spelling(part.type)};
            has_spelling = has_spelling && !part_spelling.empty();
            spelling += part_spelling;

            for (auto const dependency : this->dependencies(part.type)) {
                if (std::ranges::find(dependencies, dependency) == dependencies.end()) {
                    dependencies.push_back(dependency);
                }
            }
        } else {
            spelling += strings_.view(part.text);
        }
    }

    if (!has_spelling) {
        spelling.clear();
    }

    CppTypeShape const shape{.form = CppTypeForm::composed,
                             .parts = {static_cast<std::uint32_t>(parts_.size()),
                                       static_cast<std::uint32_t>(parts.size())},
                             .initializer_element_type = initializer_element_type,
                             .unqualified_type = unqualified_type};
    parts_.insert(parts_.end(), parts.begin(), parts.end());
    auto const result{intern_shape(spelling, dependencies, shape)};
    if (shapes_[result.value].parts.offset != shape.parts.offset) {
        parts_.resize(shape.parts.offset);
    }

    return result;
}

auto CppTypes::decltype_type(Syntax const operand, std::span<StringId const> const dependencies)
    -> CppTypeId {
    assert(operand);
    return intern_shape("", dependencies, {.form = CppTypeForm::decltype_, .operand = operand});
}

auto CppTypes::template_type(Syntax const expression, std::span<StringId const> const dependencies)
    -> CppTypeId {
    assert(expression.kind() == SyntaxKind::template_id);
    return intern_shape(
        "", dependencies, {.form = CppTypeForm::template_id, .operand = expression});
}

auto CppTypes::reference(CppTypeId const type) -> CppTypeId {
    if (shapes_[type.value].form != CppTypeForm::raw) {
        return type;
    }

    std::string const name{spelling(type)};
    if (!name.contains("::") || name.starts_with("::") || name.ends_with("::")) {
        return type;
    }

    bool component_start{true};

    auto const length{name.size()};
    for (std::size_t index{}; index < length; ++index) {
        auto const character{static_cast<unsigned char>(name[index])};
        if (character == ':' && !component_start && index + 1 < length && name[index + 1] == ':') {
            ++index;
            component_start = true;
        } else if ((std::isalpha(character) != 0 || character == '_') ||
                   (!component_start && std::isdigit(character) != 0)) {
            component_start = false;
        } else {
            return type;
        }
    }

    auto const structured{named(name, NameOrigin::global)};
    return intern_shape(name, dependencies(type), shapes_[structured.value]);
}

auto CppTypes::decorate(CppTypeId const base,
                        std::string_view const prefix,
                        std::string_view const suffix) -> CppTypeId {
    // Intern both pieces before publishing views into the shared string buffer.
    std::string const prefix_text{prefix};
    std::string const suffix_text{suffix};
    auto const before{strings_.intern(prefix_text)};
    auto const after{strings_.intern(suffix_text)};
    auto only_qualifiers = [](std::string_view text) {
        while (!text.empty()) {
            if (text.starts_with("const")) {
                text.remove_prefix(5);
            } else if (text.starts_with("volatile")) {
                text.remove_prefix(8);
            } else if (text.front() == ' ' || text.front() == '&') {
                text.remove_prefix(1);
            } else {
                return false;
            }
        }

        return true;
    };

    auto const unqualified{only_qualifiers(prefix_text) && only_qualifiers(suffix_text)
                               ? unqualified_type(base)
                               : CppTypeId{}};
    std::array const parts{
        CppTypePart{.text = before}, CppTypePart{.type = base}, CppTypePart{.text = after}};
    return compose(parts, {}, unqualified);
}

auto CppTypes::nested_type(CppTypeId const owner, std::string_view const member) -> CppTypeId {
    return nested_type(owner, strings_.intern(member));
}

auto CppTypes::nested_type(CppTypeId const owner, StringId const member) -> CppTypeId {
    auto const owner_spelling{spelling(owner)};
    auto const name{owner_spelling.empty()
                        ? std::string{}
                        : std::format("{}::{}", owner_spelling, strings_.view(member))};

    return intern_shape(
        name, dependencies(owner), {.form = CppTypeForm::nested, .owner = owner, .member = member});
}

auto CppTypes::template_type(CppTypeId const primary, std::span<CppTypeId const> const arguments)
    -> CppTypeId {
    std::vector<CppTypePart> parts{{.type = primary}, {.text = strings_.intern("<")}};

    for (auto const argument : arguments) {
        if (parts.size() != 2) {
            parts.push_back({.text = strings_.intern(", ")});
        }

        parts.push_back({.type = argument});
    }

    parts.push_back({.text = strings_.intern(">")});
    auto const element_type{primary == std.array && arguments.size() == 2 ? arguments.front()
                                                                          : CppTypeId{}};

    return compose(parts, element_type);
}

auto CppTypes::with_dependencies(CppTypeId const base, std::span<StringId const> const dependencies)
    -> CppTypeId {
    return intern_shape(spelling(base), dependencies, shapes_[base.value]);
}

auto CppTypes::spelling(CppTypeId const type) const -> std::string_view {
    return strings_.view(spelling_id(type));
}

auto CppTypes::unqualified_type(CppTypeId const type) const -> CppTypeId {
    if (type == CppTypeId{}) {
        return type;
    }

    auto const base{shapes_[type.value].unqualified_type};
    return base != CppTypeId{} ? base : type;
}

auto CppTypes::integer_type(CppTypeId const type) const -> IntegerType {
    auto const base{unqualified_type(type)};
    if (base == CppTypeId{}) {
        return {};
    }

    auto const name{spelling(base)};
    if (auto integer{fixed_width_integer(name)}; integer && integer->native_name == name) {
        return integer->type;
    }

    if (name == "int" || name == "signed int" || name == "signed") {
        return IntegerType{IntegerWidth::Bits32, true};
    }

    if (name == "unsigned" || name == "unsigned int") {
        return IntegerType{IntegerWidth::Bits32, false};
    }

    if (name == "signed char") {
        return IntegerType{IntegerWidth::Bits8, true};
    }

    if (name == "unsigned char") {
        return IntegerType{IntegerWidth::Bits8, false};
    }

    return {};
}

auto CppTypes::spelling_id(CppTypeId const type) const -> StringId {
    assert(type.value < spellings_.size());
    return spellings_[type.value];
}

auto CppTypes::dependencies(CppTypeId const type) const -> std::span<StringId const> {
    assert(type.value < spellings_.size());

    auto const range{dependencies_[type.value]};
    return std::span{dependency_uses_}.subspan(range.offset, range.count);
}

} // namespace lispb::cpp
