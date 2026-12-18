#pragma once
#include <ioj/index_span.h>

#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>

#include <vector>

namespace lispb::cpp::ir {

struct FriendDeclarations {
    std::vector<ioj::IndexSpan> names;
    std::vector<StringId> members;
    std::vector<lispb::LanguageKeyword> kind;
    std::vector<TemplateId> template_declaration;
};

} // namespace lispb::cpp::ir
