#include <lispb/schema/declarations/facade_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto FacadeSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);

    bind_access.push_back(lispb::LanguageKeyword::public_);
    method_access.push_back(lispb::LanguageKeyword::public_);
    target_access.push_back(lispb::LanguageKeyword::private_);
    friend_kind.push_back(lispb::LanguageKeyword::class_);
    lispb::detail::append_defaults(name,
                                   target_type,
                                   target_member_name,
                                   methods,
                                   validation_lines,
                                   validation_dependencies,
                                   export_specifier,
                                   friends,
                                   definitions_in_source,
                                   reference_target);

    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::facade) << 24) |
                             (index + 1)};
}

}
