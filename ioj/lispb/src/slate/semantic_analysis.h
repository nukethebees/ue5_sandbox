#pragma once

#include <lispb/slate/document.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/syntax.h>

#include <string_view>
#include <vector>

namespace lispb::slate {

void analyze_declarations(lispb::Syntax& syntax, lispb::HandleRange forms, Document& document);

}
