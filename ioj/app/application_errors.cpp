#include "app/application_errors.h"
#include <ioj/enum_strings.h>

#include <cstdio>
#include <print>

namespace ioj {
void ApplicationErrors::report() const {
    for (auto const& error : errors_) {
        if (error.severity() == ApplicationErrorSeverity::Warning) {
            std::println(stderr, "{}", strings_.view(error.message()));
            continue;
        }

        std::println(stderr, "[{}] {}", to_string(error.kind()), strings_.view(error.message()));
    }
}
}
