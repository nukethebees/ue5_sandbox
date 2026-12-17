#pragma once

#include <lispb/identifier_spelling.h>

#include <algorithm>
#include <cctype>
#include <string_view>

namespace lispb::cpp {

[[nodiscard]] inline auto is_keyword(std::string_view const value) noexcept -> bool {
    static constexpr std::string_view keywords[]{
        "alignas",       "alignof",     "and",
        "and_eq",        "asm",         "auto",
        "bitand",        "bitor",       "bool",
        "break",         "case",        "catch",
        "char",          "char16_t",    "char32_t",
        "char8_t",       "class",       "co_await",
        "co_return",     "co_yield",    "compl",
        "concept",       "const",       "const_cast",
        "consteval",     "constexpr",   "constinit",
        "continue",      "decltype",    "default",
        "delete",        "do",          "double",
        "dynamic_cast",  "else",        "enum",
        "explicit",      "export",      "extern",
        "false",         "float",       "for",
        "friend",        "goto",        "if",
        "inline",        "int",         "long",
        "mutable",       "namespace",   "new",
        "noexcept",      "not",         "not_eq",
        "nullptr",       "operator",    "or",
        "or_eq",         "private",     "protected",
        "public",        "register",    "reinterpret_cast",
        "requires",      "return",      "short",
        "signed",        "sizeof",      "static",
        "static_assert", "static_cast", "struct",
        "switch",        "template",    "this",
        "thread_local",  "throw",       "true",
        "try",           "typedef",     "typeid",
        "typename",      "union",       "unsigned",
        "using",         "virtual",     "void",
        "volatile",      "wchar_t",     "while",
        "xor",           "xor_eq",
    };
    static_assert(std::ranges::is_sorted(keywords));

    return std::ranges::binary_search(keywords, value);
}

inline auto is_reserved_identifier(std::string_view const value) noexcept -> bool {
    return is_keyword(value) || value == "module" || value == "import" || value.starts_with("__") ||
           (value.size() > 1 && value.front() == '_' &&
            std::isupper(static_cast<unsigned char>(value[1])) != 0);
}

[[nodiscard]] inline auto is_identifier(std::string_view const value) noexcept -> bool {
    return is_identifier_spelling(value) && !is_keyword(value);
}

}
