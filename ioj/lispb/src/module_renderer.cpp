#include <ioj/linear_set.h>
#include <ioj/strings.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/output_files.h>
#include <lispb/path_utils.h>

#include <span>
#include <string>
#include <utility>

namespace lispb::cpp {

auto ModuleRenderer::render_files(std::span<CppFileDefinition const> files)
    -> ErrorOr<OutputFiles> {
    using Result = ErrorOr<OutputFiles>;

    OutputFiles result;
    result.paths.reserve(files.size());
    result.contents.reserve(files.size());

    ioj::LinearSet<std::string> paths;
    paths.reserve(files.size());

    CppRenderer renderer{ir, diagnostics};

    for (auto const& file : files) {
        ioj::StringDecodeBuffer buffer;
        auto const path{ir.strings.view(file.path, buffer)};
        auto key{output_path_key(diagnostics, path)};
        RETURN_IF_ERROR(key);
        if (!paths.insert(std::move(*key))) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, file.path));
        }

        auto render_result{renderer.render(file)};
        RETURN_IF_ERROR(render_result);

        result.paths.push_back(result.files.register_path(path));
        result.contents.push_back(std::move(*render_result));
    }

    return ok<Result>(std::move(result));
}

} // namespace lispb::cpp
