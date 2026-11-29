#include <lispb/schema/declaration_query.h>

#include <codegen/schema/declaration_schema.h>
#include <codegen/schema/declarations.h>
#include <lispb/schema/source_renderer.h>
#include <lispb/strings.h>

namespace lispb::schema {
DeclarationQuery::DeclarationQuery(codegen::Declarations const& declarations,
                                   codegen::DeclarationHandle declaration)
    : declarations_{&declarations}
    , declaration_{declaration} {}
auto DeclarationQuery::exists() const -> bool {
    return declaration_.value != 0;
}
auto DeclarationQuery::name() const -> std::string_view {
    return exists() ? declarations_->strings().view(
                          codegen::declaration_name(*declarations_, declaration_))
                    : std::string_view{};
}
auto DeclarationQuery::kind() const -> std::optional<codegen::DeclarationKind> {
    return exists() ? std::optional{declaration_.kind()} : std::nullopt;
}
auto DeclarationQuery::source() const -> std::optional<std::string> {
    return exists() ? std::optional{render_declaration_source(*declarations_, declaration_)}
                    : std::nullopt;
}
}
