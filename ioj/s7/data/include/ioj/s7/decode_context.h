#pragma once

#include <ioj/s7/ast.h>
#include <ioj/s7/read_mode.h>

namespace ioj::s7 {
struct DecodeContext {
    Ast const& ast;
    NodeIndex node;
    ReadMode mode;
};
}
