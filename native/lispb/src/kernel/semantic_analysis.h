#pragma once

#include <lispb/kernel/document.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/syntax.h>

#include <string_view>
#include <vector>

namespace lispb::kernel {

void analyze_declarations(lispb::Syntax& syntax,
                          Document& document,
                          lispb::SourceFileId file,
                          lispb::HandleRange forms);

}
