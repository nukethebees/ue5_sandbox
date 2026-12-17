#pragma once

#include <lispb/diagnostics.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
struct DeclarationHandle;
struct ModuleHandle;
}
namespace lispb::schema {
class TypeGraph;
}

namespace lispb::cpp::detail {

template <typename Visit>
auto scan_soa_columns(Diagnostics& diagnostics,
                      std::string_view const body,
                      std::string_view const schema_name,
                      Visit&& visit) -> DiagnosticId {
    constexpr std::string_view marker{"$column("};
    std::size_t begin{};
    std::vector<std::string> path;
    while ((begin = body.find(marker, begin)) != std::string::npos) {
        auto const end{body.find(')', begin + marker.size())};
        if (end == std::string::npos) {
            return diagnostics.add<DiagnosticKind::unterminated_column_reference_in_soa>(
                {}, schema_name);
        }
        path.clear();
        auto part{begin + marker.size()};
        while (part <= end) {
            auto const separator{std::min(body.find('.', part), end)};
            auto const name{body.substr(part, separator - part)};
            if (name.empty() ||
                name.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789") !=
                    std::string::npos) {
                return diagnostics.add<DiagnosticKind::invalid_column_path_in_soa>({}, schema_name);
            }
            path.emplace_back(name);
            part = separator + 1;
        }
        if (auto error{visit(begin, end + 1, path)}; error.value) {
            return error;
        }

        begin = end + 1;
    }
    return {};
}

auto validate_soa_body_columns(Diagnostics& diagnostics,
                               schema::TypeGraph const& graph,
                               ModuleHandle module,
                               DeclarationHandle schema,
                               std::string_view body) -> DiagnosticId;

}
