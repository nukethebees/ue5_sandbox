#include "documentation.h"

#include "s7_export.h"

#include <lispb/compilation.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
namespace {

auto documentation_roots(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         S7Exports const& exports,
                         std::span<std::string_view const> roots)
    -> ErrorOr<std::vector<std::uint32_t>> {
    using Result = ErrorOr<std::vector<std::uint32_t>>;

    auto& strings{diagnostics.strings()};
    std::vector<std::uint32_t> records;

    for (auto const name : roots) {
        auto const before{records.size()};

        auto const count{exports.types.size()};
        for (std::uint32_t row{}; row < count; ++row) {
            if (exports.types[row].kind() == LanguageKeyword::record &&
                exports.tag(strings, graph, row) == name) {
                records.push_back(row);
                break;
            }
        }

        if (before == records.size()) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::unknown_documentation_root>({}, name));
        }
    }

    return ok<Result>(std::move(records));
}

auto scheme_reference(Strings const& strings,
                      TypeGraph const& graph,
                      S7Exports const& exports,
                      std::vector<std::uint32_t> records) -> std::string {
    std::string result{"# Scheme settings reference\n"};

    for (std::size_t index{}; index < records.size(); ++index) {
        auto const row{records[index]};
        auto const type{exports.types[row]};
        result += "\n## `";
        result += exports.tag(strings, graph, row);
        result += "`\n\n| Member | Type | Enum values |\n| --- | --- | --- |\n";

        for (auto const member : graph.records.members(type)) {
            auto const key{scheme_field_name(strings, graph.records.member_name[member])};
            auto const member_type{graph.records.member_type.type(member)};

            result += exports.flags[row].positional() ? "| `" : "| `:";
            result += key + "` | `";
            result += strings.view(graph.name(member_type));
            result += "` |";

            if (member_type.kind() == LanguageKeyword::record) {
                if (auto const nested{exports.find(member_type)};
                    nested && !std::ranges::contains(records, *nested)) {
                    records.push_back(*nested);
                }
            }

            if (member_type.kind() == LanguageKeyword::enum_) {
                auto const& enums{graph.enums};
                for (auto const value : enums.values(member_type)) {
                    result += " `'";
                    result += strings.view(enums.spelling(value));
                    result += '`';
                }
            }

            result += " |\n";
        }
    }

    return result;
}

} // namespace

auto generate_documentation(Diagnostics& diagnostics,
                            Compilation& compilation,
                            TypeGraph const& graph,
                            S7Exports const& exports,
                            std::filesystem::path const& path,
                            std::span<std::string_view const> roots) -> DiagnosticId {
    using Result = DiagnosticId;

    if (!path.empty()) {
        auto records{documentation_roots(diagnostics, graph, exports, roots)};
        RETURN_IF_ERROR(records);
        compilation.artifacts.push_back(
            {path, scheme_reference(diagnostics.strings(), graph, exports, std::move(*records))});
    }

    return {};
}
}
