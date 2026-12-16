#pragma once
#include <ioj/index_span.h>
#include <ioj/sim/expressions/expr_handle.h>

namespace ioj::sim {
struct EventTrigger {
    ExprHandle condition;
    IndexSpan events;
};
}
