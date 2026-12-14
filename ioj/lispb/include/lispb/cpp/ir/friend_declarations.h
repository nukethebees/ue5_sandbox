#pragma once
#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>

#include <vector>

namespace lispb::cpp::ir {

struct FriendDeclarations {
    std::vector<Range> names;
    std::vector<StringId> members;
    std::vector<lispb::LanguageKeyword> kind;
    std::vector<TemplateId> template_declaration;
};

} // namespace lispb::cpp::ir
