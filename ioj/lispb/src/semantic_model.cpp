#include <lispb/semantic_model.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>

namespace lispb {

void SemanticModel::register_type(TypeId type) {
    switch (type.kind()) {
        case LanguageKeyword::record:
            records.functions.emplace_back();
            break;
        case LanguageKeyword::table:
            detail::append_defaults(
                soas.functions, soas.mutable_view_functions, soas.const_view_functions);
            break;
        case LanguageKeyword::facade: {
            auto& rows{facades};
            rows.bind_access.push_back(lispb::LanguageKeyword::public_);
            rows.method_access.push_back(lispb::LanguageKeyword::public_);
            rows.target_access.push_back(lispb::LanguageKeyword::private_);
            rows.friend_kind.push_back(lispb::LanguageKeyword::class_);
            detail::append_defaults(rows.target_type,
                                    rows.target_member_name,
                                    rows.methods,
                                    rows.validation_lines,
                                    rows.validation_dependencies,
                                    rows.export_specifier,
                                    rows.friends,
                                    rows.definitions_in_source,
                                    rows.reference_target);
            break;
        }
        default:
            break;
    }
}

}
