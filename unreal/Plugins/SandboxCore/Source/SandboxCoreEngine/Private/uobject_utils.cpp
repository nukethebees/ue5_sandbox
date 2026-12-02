#include <SandboxCoreEngine/uobject_utils.h>

#include <SandboxCore/error_msg.h>
#include <SandboxCore/log_categories.h>

#include "Containers/UnrealString.h"
#include "UObject/Object.h"

namespace ioj {
auto report_invalid_uobject_ptrs(std::initializer_list<NamedUObjectPtr> ptrs) -> FErrorMsg {
    FErrorMsg error_msg;
    for (auto const& ptr : ptrs) {
        if (!IsValid(ptr.object)) {
            error_msg.message += FString::Printf(TEXT("    %s\n"), ptr.name);
        }
    }

    return error_msg;
}

void fatal_if_uobject_ptrs_invalid(std::initializer_list<NamedUObjectPtr> ptrs) {
    auto const error_msg{report_invalid_uobject_ptrs(ptrs)};
    if (!error_msg.has_error()) {
        return;
    }

    UE_LOG(LogSandboxCore, Fatal, TEXT("UObject pointers are invalid:\n%s"), *error_msg.message);
}
}
