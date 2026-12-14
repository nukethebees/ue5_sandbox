#pragma once

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Parameters {
    std::vector<lispb::LanguageKeyword> kinds;
    std::vector<lispb::StringId> names;
    std::vector<lispb::SourceSpan> spans;
};

}
