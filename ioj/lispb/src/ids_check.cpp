#include <lispb/cpp/cpp_declaration_id.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/template_id.h>
#include <lispb/cpp/template_parameter_id.h>
#include <lispb/expr.h>
#include <lispb/index.h>

namespace lispb {

static_assert(sizeof(Index<void>) == 4);
static_assert(sizeof(Expr) == 4);

}

namespace lispb::cpp {

static_assert(sizeof(CppDeclarationId) == 4);
static_assert(sizeof(Expr) == 4);
static_assert(sizeof(NodeId) == 4);
static_assert(sizeof(TemplateId) == 4);
static_assert(sizeof(TemplateParameterId) == 4);

}
