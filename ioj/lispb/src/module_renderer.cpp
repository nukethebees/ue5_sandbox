#include <ioj/linear_set.h>
#include <ioj/require.h>
#include <ioj/strings.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/output_files.h>
#include <lispb/path_utils.h>

#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace lispb::cpp {

auto ModuleRenderer::render_files(std::span<CppFileDefinition const> files)
    -> ErrorOr<OutputFiles> {
    using Result = ErrorOr<OutputFiles>;

    OutputFiles result;
    ioj::require(files.size() <= result.contents.max_size() &&
                     files.size() <= result.paths.max_size(),
                 "Too many generated files");
    auto const count{static_cast<std::uint32_t>(files.size())};
    result.paths.reserve(count);
    result.contents.reserve(count);

    ioj::LinearSet<std::string> paths;
    paths.reserve(files.size());

    CppRenderer renderer{ir, diagnostics};

    for (auto const& file : files) {
        auto const path{ir.strings.view(file.path)};
        auto key{output_path_key(diagnostics, path.as_view())};
        RETURN_IF_ERROR(key);
        if (!paths.insert(std::move(*key))) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, file.path));
        }

        auto render_result{renderer.render(file)};
        RETURN_IF_ERROR(render_result);

        result.paths.push_back(result.files.register_path(path.as_view()));
        result.contents.push_back(*render_result);
    }

    result.storage = std::move(renderer.output());
    return ok<Result>(std::move(result));
}

} // namespace lispb::cpp
