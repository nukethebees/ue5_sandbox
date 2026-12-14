#pragma once

#include <lispb/language_keyword.h>
#include <lispb/slate/range.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Boxes {
    std::vector<lispb::LanguageKeyword> orientations;
    std::vector<Range> slots;
    std::vector<lispb::SourceSpan> spans;
};

}
