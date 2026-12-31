#pragma once

#include <ioj/require.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/record_reader.h>
#include <ioj/settings/spark_range_endpoints.h>
#include <ioj/settings/spark_scalar_range.h>

namespace ioj::s7 {
template <>
struct TypeReader<presentation::SparkScalarRange> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode mode)
        -> presentation::SparkScalarRange {
        auto endpoints{s7::read<presentation::SparkRangeEndpoints>(ast, node, mode)};
        require(presentation::SparkScalarRange::valid_endpoint(endpoints.min) &&
                    presentation::SparkScalarRange::valid_endpoint(endpoints.max),
                "Expected a finite nonnegative spark range endpoint");
        return presentation::SparkScalarRange{endpoints.min, endpoints.max};
    }
};
}
