#include <ioj/index.h>

#include <lispb/cpp/cpp_declaration_id.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/node_id.h>
#include <lispb/expr.h>

namespace lispb {

static_assert(sizeof(ioj::Index<void>) == 4);
static_assert(sizeof(Expr) == 4);

}

namespace lispb::cpp {

static_assert(sizeof(CppDeclarationId) == 4);
static_assert(sizeof(Expr) == 4);
static_assert(sizeof(NodeId) == 4);

}
