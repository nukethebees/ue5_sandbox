#include <ioj/layout/analysis_settings.hpp>

namespace ioj::layout {
void AnalysisSettings::erase_declaration(lispb::schema::DeclarationId declaration) {
    access_sets.erase(declaration);
    varint_distributions.erase(declaration);
    union_distributions.erase(declaration);
}
void AnalysisSettings::rename_member(lispb::schema::DeclarationId declaration,
                                     std::string_view before,
                                     std::string_view after) {
    auto const found{access_sets.find(declaration)};
    if (found != access_sets.end()) {
        found->second.rename(before, after);
    }
}
void AnalysisSettings::erase_member(lispb::schema::DeclarationId declaration,
                                    std::string_view name) {
    auto const found{access_sets.find(declaration)};
    if (found != access_sets.end()) {
        found->second.erase(name);
    }
}
}
