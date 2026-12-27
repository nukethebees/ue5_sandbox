#pragma once

#include <ioj/expected.h>
#include <ioj/frequency.h>
#include <ioj/s7/reader.h>

namespace ioj::s7 {
template <>
struct TypeReader<Frequency> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<Frequency> {
        auto value{s7::read<double>(ast, node, path, mode)};
        if (!value) {
            return ioj::err<ReadResult<Frequency>>(std::move(value.error()));
        }
        if (auto frequency{Frequency::try_make(*value)}) {
            return *frequency;
        }
        return read_error(
            AstErrorCode::InvalidNumber, path, "Frequency must be finite and at least 1e-300 Hz");
    }
};
}
