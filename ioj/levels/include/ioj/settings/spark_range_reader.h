#pragma once

#include <ioj/s7/reader.h>
#include <ioj/s7/record_reader.h>
#include <ioj/settings/spark_range_endpoints.h>
#include <ioj/settings/spark_scalar_range.h>

#include <expected>
#include <string_view>
#include <utility>

namespace ioj::s7 {
template <>
struct TypeReader<presentation::SparkScalarRange> {
    static auto read(Ast const& ast, NodeIndex node, std::string_view path, ReadMode mode)
        -> ReadResult<presentation::SparkScalarRange> {
        auto endpoints{s7::read<presentation::SparkRangeEndpoints>(ast, node, path, mode)};
        if (!endpoints) {
            return std::unexpected{std::move(endpoints.error())};
        }

        auto const valid_min{presentation::SparkScalarRange::valid_endpoint(endpoints->min)};
        if (!valid_min || !presentation::SparkScalarRange::valid_endpoint(endpoints->max)) {
            return read_error(AstErrorCode::InvalidNumber,
                              field_path(path, valid_min ? "max" : "min"),
                              "Expected a finite nonnegative spark range endpoint");
        }

        return presentation::SparkScalarRange{endpoints->min, endpoints->max};
    }
};
}
