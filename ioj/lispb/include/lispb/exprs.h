#pragma once

#include <lispb/expr_id.h>

namespace lispb {
struct Exprs {
    using Id = ExprId;
    using Kind = ExprKind;
    using Index = ExprIdx;
};
}
