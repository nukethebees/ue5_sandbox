#include <lispb/schema.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/declarations/resolved_cpp_type_use.h>
#include <lispb/schema/declarations/type_refs.h>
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
                      Declarations& declarations,
                      std::optional<StringId> declared) -> ErrorOr<ResolvedCppTypeUse> {
    using Result = ErrorOr<ResolvedCppTypeUse>;

    auto const& references{declarations.type_refs};
    auto const reference{reference_id};
    auto& cpp_types{declarations.cpp_types};
    auto const name{std::string{cpp_types.strings().view(references.name[reference])}};
    cpp::CppTypeId result;

    auto const* logical{references.logical(reference)};
    auto const binding{references.targets.find(reference)};
    if (binding != references.targets.end()) {
        result = declarations.bindings.at(binding->second).mapping;
    }

    if (declared && !declared->value) {
        auto const plain{!references.nested[reference] && !references.suffix[reference].value};
        PhysicalTypeUse physical;
        physical.form = plain ? PhysicalTypeForm::value : PhysicalTypeForm::unsupported;
        physical.flags.set_names_semantic_type(plain);

        return ok<Result>(ResolvedCppTypeUse{cpp_types.intern(""), physical});
    }

    if (!result.value) {
        if (declared) {
            result = cpp_types.intern(cpp_types.strings().view(*declared));
        } else if (logical) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::unknown_logical_type_reference>({}, name));
        } else {
            auto const& spelling{name};
            if (auto integer{cpp::fixed_width_integer(name)}) {
                result = cpp_types.std.integer(bit_count(integer->type.width()),
                                               integer->type.is_signed());
            } else if (spelling == "std::size_t") {
                result = cpp_types.std.size_t;
            } else if (spelling == "std::ptrdiff_t") {
                result = cpp_types.std.ptrdiff_t;
            } else {
                result = cpp_types.intern(spelling);
            }
        }
    }

    result = cpp_types.reference(result);
    auto const base{result};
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
    auto names{!references.nested[reference]};
    if (names && !declared) {
        auto const original{suffix.empty() ? physical
                                           : classify_physical_type_use(cpp_types, base)};
        names = original.form == PhysicalTypeForm::value &&
                original.object_spelling == physical.object_spelling;
    }

    physical.flags.set_names_semantic_type(names);
    return ok<Result>(ResolvedCppTypeUse{.cpp_type = result, .physical = physical});
}

auto native_spelling(std::string const& spelling) -> std::string {
    if (auto type{cpp::fixed_width_integer(spelling)}) {
        return std::string{type->native_name};
    }

    return spelling;
}

} // namespace lispb
