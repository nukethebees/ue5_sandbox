#include <codegen/sexpr/source_expansion.h>

#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_span.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <codegen/sexpr/token_kind.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::codegen::sexpr {
namespace {
class Preprocessor {
  public:
    Preprocessor(Syntax& syntax,
                 std::vector<std::filesystem::path> const& include_directories,
                 IncludeContents contents)
        : syntax_{syntax}
        , include_directories_{include_directories}
        , contents_{contents} {}

    auto run(SourceFileId input_file, std::filesystem::path const& input) -> ExpandedSource {
        source_directory_ = std::filesystem::absolute(input).lexically_normal().parent_path();
        auto const forms{load(input, false, {}, input_file)};
        return {lispb::codegen::sexpr::expand_forms(syntax_, syntax_.range(forms)),
                {loaded_files_.begin(), loaded_files_.end()}};
    }
  private:
    [[noreturn]] void fail(SourceSpan const span, std::string const& message) const {
        syntax_.sources().diagnostics().fail(syntax_.sources(), span, message);
    }
    auto resolve(FormId const form, std::filesystem::path const& including) const
        -> std::filesystem::path {
        if (syntax_.children(form).size() != 2 ||
            syntax_.kind(syntax_.children(form)[1]) != TokenKind::string) {
            fail(syntax_.token_span(form), "include requires one quoted relative path");
        }
        std::filesystem::path const requested{syntax_.text(syntax_.children(form)[1])};
        if (requested.empty() || requested.has_root_path()) {
            fail(syntax_.token_span(form), "include requires a nonempty relative path");
        }
        std::vector<std::filesystem::path> candidates{including.parent_path() / requested};
        for (auto const& directory : include_directories_) {
            candidates.push_back(directory / requested);
        }
        std::string searched;
        for (auto const& candidate : candidates) {
            if (std::filesystem::is_regular_file(candidate)) {
                return candidate;
            }
            std::format_to(std::back_inserter(searched),
                           "\n  {}",
                           candidate.lexically_normal().generic_string());
        }
        fail(syntax_.token_span(form),
             std::format(
                 "include not found: {}\nsearched:{}", requested.generic_string(), searched));
    }

    auto load(std::filesystem::path const& input,
              bool const included,
              SourceSpan const invocation,
              SourceFileId root = {}) -> std::vector<FormId> {
        auto const path{root.value ? std::filesystem::absolute(input).lexically_normal()
                                   : std::filesystem::canonical(input)};
        if (std::ranges::find(active_files_, path) != active_files_.end()) {
            std::string chain;
            for (auto const& active : active_files_) {
                std::format_to(std::back_inserter(chain), "\n  {}", active.generic_string());
            }
            fail(invocation, std::format("include cycle:{}\n  {}", chain, path.generic_string()));
        }
        if (!loaded_files_.insert(path).second) {
            return {};
        }
        active_files_.push_back(path);
        auto const file{
            root.value ? root
                       : syntax_.sources().load(
                             path,
                             contents_ == IncludeContents::declarations
                                 ? path.generic_string()
                                 : path.lexically_relative(source_directory_).generic_string())};
        auto const forms{lispb::codegen::sexpr::read_forms(syntax_, file)};
        std::vector<FormId> result;
        for (std::uint32_t index{}; index < forms.count; ++index) {
            auto const form{syntax_.forms(forms)[index]};
            if (syntax_.head(form) == "include") {
                result.append_range(load(resolve(form, path), true, syntax_.token_span(form)));
            } else if (included && contents_ == IncludeContents::macros &&
                       syntax_.head(form) != "defmacro") {
                fail(syntax_.token_span(form),
                     "included files may contain only include and defmacro declarations");
            } else {
                result.push_back(form);
            }
        }
        active_files_.pop_back();
        return result;
    }

    Syntax& syntax_;
    std::vector<std::filesystem::path> const& include_directories_;
    IncludeContents contents_;
    std::filesystem::path source_directory_;
    std::set<std::filesystem::path> loaded_files_;
    std::vector<std::filesystem::path> active_files_;
};

}

auto expand_source(Syntax& syntax,
                   SourceFileId file,
                   std::filesystem::path const& input,
                   std::vector<std::filesystem::path> const& include_directories,
                   IncludeContents contents) -> ExpandedSource {
    return Preprocessor{syntax, include_directories, contents}.run(file, input);
}

}
