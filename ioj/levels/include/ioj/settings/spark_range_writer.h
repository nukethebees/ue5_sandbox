#pragma once

#include <ioj/settings/spark_range_endpoints_writer.h>
#include <ioj/settings/spark_scalar_range.h>

namespace ioj::s7 {
template <>
struct TypeWriter<presentation::SparkScalarRange> {
    static auto write(SExprIR& ir, presentation::SparkScalarRange const& range) -> Expr {
        return s7::write(ir, range.ref());
    }
};
}
