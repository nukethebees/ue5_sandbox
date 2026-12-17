#include <lispb/project_loader.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace lispb {

namespace {
using P = lispb::LanguageKeyword;

auto names(Diagnostics& diagnostics,
           Sources const& sources,
           Tokens const& tokens,
           Forms const& forms,
           FormId const form,
           std::string_view const purpose) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (!forms.is_list(tokens, form)) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_be_a_list>(
            forms.token_span(tokens, form), purpose));
    }
    std::vector<StringId> result;
    for (auto const child : forms.children(form)) {
        auto identifier_result{forms.identifier(diagnostics, sources, tokens, child, purpose)};
        RETURN_IF_ERROR(identifier_result);
        result.push_back(*identifier_result);
    }
    return ok<Result>(std::move(result));
}
auto output_path(Diagnostics& diagnostics,
                 Sources const& sources,
                 Tokens const& tokens,
                 Forms const& forms,
                 FormId form,
                 std::string_view purpose) -> ErrorOr<std::filesystem::path> {
    using Result = ErrorOr<std::filesystem::path>;

    auto const base{forms.head_keyword(tokens, form)};
    if (!forms.is_list(tokens, form) || forms.children(form).size() != 2 ||
        base != P::project_path) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_be_project_path>(
            forms.token_span(tokens, form), purpose));
    }
    auto text_id_result{forms.text_id(diagnostics, sources, tokens, forms.child(form, 1), purpose)};
    RETURN_IF_ERROR(text_id_result);
    auto const path_id{*text_id_result};
    auto const value{std::filesystem::path{sources.strings().view(path_id)}};
    if (value.is_absolute() || value.has_root_path()) {
        return err<Result>(diagnostics.add<DiagnosticKind::must_be_relative>(
            forms.token_span(tokens, forms.child(form, 1)), purpose));
    }
    return ok<Result>(value);
}

auto analyze_project(Diagnostics& diagnostics,
                     Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     lispb::SourceFileId file,
                     lispb::HandleRange roots,
                     std::filesystem::path const& project_path) -> ErrorOr<Project> {
    using Result = ErrorOr<Project>;

    if (roots.count != 1 ||
        forms.head_keyword(tokens, forms.items(roots).front()) != LanguageKeyword::project) {
        auto const span{(roots.count == 0) ? SourceSpan{.file = file}
                                           : forms.token_span(tokens, forms.items(roots).front())};
        return err<Result>(
            diagnostics.add<DiagnosticKind::project_must_contain_exactly_one_lispb_project_form>(
                span));
    }

    auto const root{forms.items(roots).front()};
    auto project_fields_result{Fields::make(diagnostics,
                                            sources,
                                            tokens,
                                            forms,
                                            root,
                                            LanguageKeyword::project,
                                            0,
                                            is_project_properties,
                                            is_project_declarations)};
    RETURN_IF_ERROR(project_fields_result);
    auto const project_fields{std::move(*project_fields_result)};

    auto version_result{project_fields.required(diagnostics, tokens, forms, P::language_version)};
    RETURN_IF_ERROR(version_result);
    auto const version{*version_result};
    auto integer_result{
        evaluator.integer(diagnostics, sources, tokens, forms, version, "language version")};
    RETURN_IF_ERROR(integer_result);
    if ((*integer_result) != SignedMagnitude{2}) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::unsupported_lispb_language_version_expected_2>(
                forms.token_span(tokens, version)));
    }

    Project project{sources.strings()};
    auto required_result{project_fields.required(diagnostics, tokens, forms, P::project_root)};
    RETURN_IF_ERROR(required_result);
    auto text_result{forms.text(diagnostics, sources, tokens, *required_result, "project root")};
    RETURN_IF_ERROR(text_result);
    project.root = (project_path.parent_path() / *text_result).lexically_normal();
    DiagnosticId first_error{};
    for (auto const declaration : project_fields.declarations()) {
        auto analyze_item = [&]() -> DiagnosticId {
            using Result = DiagnosticId;

            auto fields_result{Fields::make(diagnostics,
                                            sources,
                                            tokens,
                                            forms,
                                            declaration,
                                            LanguageKeyword::module_,
                                            2,
                                            is_project_module_properties)};
            RETURN_IF_ERROR(fields_result);
            auto const fields{std::move(*fields_result)};

            auto text_result{forms.text(
                diagnostics, sources, tokens, fields.positional(forms, 1), "module source")};
            RETURN_IF_ERROR(text_result);
            auto const path{*text_result};
            auto identifier_result{forms.identifier(
                diagnostics, sources, tokens, fields.positional(forms, 0), "module name")};
            RETURN_IF_ERROR(identifier_result);
            auto const module_name{*identifier_result};
            std::error_code ec;
            auto source{std::filesystem::weakly_canonical(project.root / path, ec)};
            if (ec) {
                return diagnostics.add<DiagnosticKind::cannot_resolve_path>(
                    forms.token_span(tokens, declaration), path, ec.message());
            }
            StringId registry_name{};
            std::filesystem::path destination{"."};
            std::vector<StringId> dependencies;
            if (auto imports{fields.optional(tokens, forms, P::imports)}) {
                auto names_result{
                    names(diagnostics, sources, tokens, forms, *imports, "module imports")};
                RETURN_IF_ERROR(names_result);
                dependencies = std::move(*names_result);
            }
            if (auto registry{fields.optional(tokens, forms, P::types)}) {
                auto identifier_result2{forms.identifier(
                    diagnostics, sources, tokens, *registry, "type registry module")};
                RETURN_IF_ERROR(identifier_result2);
                registry_name = *identifier_result2;
                dependencies.push_back(registry_name);
            }
            if (auto output{fields.optional(tokens, forms, P::output_root)}) {
                auto output_path_result{
                    output_path(diagnostics, sources, tokens, forms, *output, "output root")};
                RETURN_IF_ERROR(output_path_result);
                destination = std::move(*output_path_result);
            }
            auto append_result{project.append(diagnostics,
                                              forms.token_span(tokens, declaration),
                                              module_name,
                                              std::move(source),
                                              registry_name,
                                              destination,
                                              dependencies)};
            RETURN_IF_ERROR(append_result);
            auto const target{*append_result};
            if (auto const artifact{fields.optional(tokens, forms, P::artifact)}) {

                if (!forms.is_list(tokens, *artifact) || forms.children(*artifact).size() != 2) {
                    return diagnostics.add<
                        DiagnosticKind::expected_a_documentation_path_and_a_list_of_root_record>(
                        forms.token_span(tokens, *artifact));
                }
                auto const parts{forms.children(*artifact)};
                auto record_names_result{
                    names(diagnostics, sources, tokens, forms, parts[1], "root record tags")};
                RETURN_IF_ERROR(record_names_result);
                auto record_names{std::move(*record_names_result)};
                lispb::HandleRange range{
                    static_cast<std::uint32_t>(project.documentation_roots.size()),
                    static_cast<std::uint32_t>(record_names.size())};
                auto text_id_result{
                    forms.text_id(diagnostics, sources, tokens, parts[0], "documentation path")};
                RETURN_IF_ERROR(text_id_result);
                project.documentation.add(target, *text_id_result, range);
                project.documentation_roots.append_range(record_names);
            }

            return {};
        };
        if (auto failure{analyze_item()}; failure.value && !first_error.value) {
            first_error = failure;
        }
    }
    if (first_error.value) {
        return err<Result>(FailureId::make(first_error));
    }

    RETURN_IF_ERROR(project.resolve(diagnostics, forms.token_span(tokens, root)));

    return ok<Result>(std::move(project));
}

}

auto load_project(Diagnostics& diagnostics, Sources& sources, std::filesystem::path const& path)
    -> ErrorOr<Project> {
    using Result = ErrorOr<Project>;

    std::error_code ec;
    auto const project_path{std::filesystem::absolute(path, ec).lexically_normal()};
    if (ec) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::cannot_resolve_path>({}, path.string(), ec.message()));
    }
    auto file_result{sources.load(diagnostics, project_path)};
    RETURN_IF_ERROR(file_result);
    auto const file{*file_result};
    Tokens tokens;
    Forms forms;
    Evaluator evaluator;
    auto roots_result{expand_source(diagnostics, sources, tokens, forms, evaluator, file)};
    RETURN_IF_ERROR(roots_result);
    auto const roots{*roots_result};
    return analyze_project(
        diagnostics, sources, tokens, forms, evaluator, file, roots, project_path);
}
}
