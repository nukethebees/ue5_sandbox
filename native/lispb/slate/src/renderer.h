#pragma once

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/indices.h>
#include <lispb/slate/document.h>
#include <lispb/slate/indices.h>
#include <lispb/syntax/sources.h>

#include <string>
#include <string_view>

namespace lispb::slate {

auto lower(std::string_view source_path,
           lispb::Sources const& sources,
           Document const& document,
           DeclarationId declaration,
           lispb::codegen::CppIR& ir) -> lispb::codegen::CppFileId;

}
