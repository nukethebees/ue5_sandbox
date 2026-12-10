#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/cpp/record_kind.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct FriendDeclarations {
    std::vector<StringId> name;
    std::vector<RecordKind> kind;
    std::vector<TemplateId> template_declaration;
    std::vector<CppTypeId> type;
};

} // namespace lispb::cpp::ir
