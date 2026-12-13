#pragma once

#include <ioj/settings/spark_range_endpoints_reader.h>
#include <ioj/settings/spark_scalar_range.h>

#include <expected>
#include <string_view>
#include <utility>

namespace ioj::s7 {
template <>
struct TypeReader<presentation::SparkScalarRange> {
    static auto read(Reader const& reader, NodeIndex node, std::string_view path)
        -> ReadResult<presentation::SparkScalarRange> {
        auto endpoints{s7::read<presentation::SparkRangeEndpoints>(reader, node, path)};
        if (!endpoints) {
            return std::unexpected{std::move(endpoints.error())};
        }
        return presentation::SparkScalarRange{endpoints->min, endpoints->max};
    }
};
}
