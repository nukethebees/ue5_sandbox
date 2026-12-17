#include <lispb/schema.h>

#include <ioj/expected.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/declarations/resolved_cpp_type_use.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {

auto resolve_type_use(Diagnostics& diagnostics,
                      TypeRefId const reference_id,
                      TypeRegistry const& types) -> ErrorOr<ResolvedCppTypeUse> {
    using Result = ErrorOr<ResolvedCppTypeUse>;

    auto const& references{types.declarations.type_refs};
    auto const reference{references.index(reference_id)};
    auto& cpp_types{types.cpp_types};
    auto const name{std::string{cpp_types.strings().view(references.name[reference])}};
    cpp::CppTypeId result;
    if (auto const* logical{references.logical(reference_id)}) {
        auto const found{types.find(logical->spelling)};
        if (!found.has_value()) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::unknown_cpp_type_reference>({}, name));
        }
        result = types.registered.cpp_type[types.registered.index(*found)];
    } else {
        auto const spelling{native_spelling(name)};
        if (auto const integer{std::ranges::find(cpp::fixed_width_integer_types,
                                                 spelling,
                                                 &cpp::FixedWidthIntegerType::native_name)};
            integer != cpp::fixed_width_integer_types.end()) {
            result =
                cpp_types.std.integer(bit_count(integer->type.width()), integer->type.is_signed());
        } else if (spelling == "std::size_t") {
            result = cpp_types.std.size_t;
        } else if (spelling == "std::ptrdiff_t") {
            result = cpp_types.std.ptrdiff_t;
        } else {
            result = cpp_types.intern(spelling);
        }
    }

    result = cpp_types.reference(result);
    auto const base{classify_physical_type_use(cpp_types, result)};
    std::string suffix;
    if (references.nested[reference].has_value()) {
        suffix += "::";
        suffix += cpp_types.strings().view(*references.nested[reference]);
    }
    suffix += cpp_types.strings().view(references.suffix[reference]);
    if (!suffix.empty()) {
        result = cpp_types.decorate(result, "", suffix);
    }
    auto physical{classify_physical_type_use(cpp_types, result)};
    physical.flags.set_names_semantic_type(!references.nested[reference].has_value() &&
                                           cpp_types.strings().view(physical.object_spelling) ==
                                               cpp_types.strings().view(base.object_spelling) &&
                                           base.form == PhysicalTypeForm::value);
    return ioj::ok<Result>(ResolvedCppTypeUse{.cpp_type = result, .physical = physical});
}

auto resolve_type(Diagnostics& diagnostics, TypeRefId const reference, TypeRegistry const& types)
    -> ErrorOr<cpp::CppTypeId> {
    using Result = ErrorOr<cpp::CppTypeId>;

    auto resolve_type_use_result{resolve_type_use(diagnostics, reference, types)};
    if (!resolve_type_use_result) {
        return ioj::err<Result>(resolve_type_use_result.error());
    }
    return ioj::ok<Result>((*resolve_type_use_result).cpp_type);
}

auto native_spelling(std::string const& spelling) -> std::string {
    for (auto const& type : cpp::fixed_width_integer_types) {
        if (spelling == type.name) {
            return std::string{type.native_name};
        }
    }
    return spelling;
}

} // namespace lispb
