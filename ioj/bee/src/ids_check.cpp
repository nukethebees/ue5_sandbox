#include <ioj/index.h>

#include <bee/cpp/cpp_declaration_id.h>
#include <bee/cpp/expr.h>
#include <bee/cpp/node_id.h>
#include <bee/expr.h>

namespace bee {

static_assert(sizeof(ioj::Index<void>) == 4);
static_assert(sizeof(Expr) == 4);

}

namespace bee::cpp {

static_assert(sizeof(CppDeclarationId) == 4);
static_assert(sizeof(Expr) == 4);
static_assert(sizeof(NodeId) == 4);

}
