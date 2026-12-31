#pragma once

#include <ioj/frequency.h>
#include <ioj/s7/reader.h>

namespace ioj::s7 {
template <>
struct TypeReader<Frequency> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode) -> Frequency {
        return Frequency::make(s7::read<double>(ast, node, mode));
    }
};
}
