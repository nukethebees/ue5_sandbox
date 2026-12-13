#include <UnsupportedReader_reader.h>

auto read_unsupported(ioj::s7::Reader const& reader, ioj::s7::NodeIndex node) {
    return ioj::s7::read<codegen_compile_fixture::UnsupportedReader>(reader, node, "record");
}
