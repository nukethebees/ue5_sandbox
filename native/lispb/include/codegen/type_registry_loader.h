#pragma once

#include <codegen/loaded_type_registry.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/indices.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/source_file_kind.h>
#include <codegen/sexpr/source_span.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/compiler_storage.h>
#include <lispb/diagnostics.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace lispb::codegen {
namespace detail {

auto parse_registry_form(sexpr::Parser const& parser,
                         sexpr::FormId form,
                         LoadedTypeRegistry& result) -> std::optional<std::string_view>;

}

template <typename ResolveInclude>
auto parse_type_registry(CompilerStorage& storage,
                         sexpr::SourceFileId root,
                         ResolveInclude&& resolve_include) -> LoadedTypeRegistry {
    auto& syntax{storage.syntax};
    sexpr::Parser const parser{syntax};
    LoadedTypeRegistry result{
        .types = TypeRegistry{storage.registered_types}, .sources = {}, .declarations = {}};
    std::set<sexpr::SourceFileId> loaded;
    std::vector<sexpr::SourceFileId> active;
    auto parse = [&](auto&& self, sexpr::SourceFileId const file) -> void {
        if (std::ranges::contains(active, file)) {
            sexpr::SourceSpan span{};
            span.file = file;
            storage.diagnostics.fail(
                syntax.sources(),
                span,
                std::format("Cyclic type registry include: {}", storage.sources.path(file)));
        }
        if (!loaded.insert(file).second) {
            return;
        }

        active.push_back(file);
        syntax.sources().set_kind(file, sexpr::SourceFileKind::type_registry);
        auto const forms{sexpr::read_forms(syntax, file)};
        result.sources.push_back(file);
        std::vector<sexpr::SourceFileId> include_targets;
        std::vector<sexpr::SourceSpan> include_spans;
        for (std::uint32_t index{}; index < forms.count; ++index) {
            auto const form{syntax.forms(forms)[index]};
            auto const include{detail::parse_registry_form(parser, form, result)};
            if (!include) {
                continue;
            }

            try {
                auto const target{resolve_include(file, *include)};
                self(self, target);
                include_targets.push_back(target);
                include_spans.push_back(syntax.span(form));
            } catch (sexpr::SourceError const&) {
                throw;
            } catch (std::runtime_error const& error) {
                parser.fail(form, error.what());
            } catch (std::invalid_argument const& error) {
                parser.fail(form, error.what());
            }
        }

        syntax.sources().set_includes(file, include_targets, include_spans);
        active.pop_back();
    };
    parse(parse, root);
    return result;
}

}
