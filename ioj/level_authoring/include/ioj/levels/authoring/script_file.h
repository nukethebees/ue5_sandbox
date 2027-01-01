#pragma once

#include <ioj/s7/ast.h>
#include <ioj/s7/sources.h>

#include <optional>
#include <string_view>

namespace ioj::s7 {
struct ModuleInput;
}

namespace ioj::levels::authoring {
// Without an explicit library, use the parent of the level's containing directory.
[[nodiscard]] auto read_script_file(s7::S7Sources& sources,
                                    std::string_view path,
                                    std::optional<std::string_view> script_root,
                                    char const* export_name,
                                    s7::ModuleInput* module = nullptr,
                                    s7::S7FileIndex* source = nullptr) -> s7::Ast;
}
