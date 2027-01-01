#include <ioj/levels/authoring/script_file.h>

#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/s7/interpreter.h>

namespace ioj::levels::authoring {
auto read_script_file(s7::S7Sources& sources,
                      std::string_view path,
                      std::optional<std::string_view> script_root,
                      char const* export_name,
                      s7::ModuleInput* module,
                      s7::S7FileIndex* source) -> s7::Ast {
    if (module) {
        module->imported = false;
    }
    FrameArray<char> absolute;
    auto const file{absolute_path(path, absolute)};
    require(file.has_value(), "Invalid script path");
    auto const directory{paths::parent(*file)};
    s7::Interpreter interpreter{
        {.script_library_root_utf8 = script_root.value_or(paths::parent(directory)),
         .module_input = module}};
    return interpreter.import_ast(sources, directory, paths::filename(*file), export_name, source);
}
}
