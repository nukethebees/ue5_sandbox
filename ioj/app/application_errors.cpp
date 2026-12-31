#include "app/application_errors.h"

#include <ioj/enum_strings.h>

#include <cstdio>
#include <print>

namespace ioj {
void ApplicationErrors::report() const {
    std::uint32_t file_error_idx{0};

    for (auto const& error : errors_) {
        auto const err_msg{strings_.view(error.message())};
        auto const kind{error.kind()};

        if (kind == ApplicationErrorKind::FileError) {
            auto const& file_err{file_errors_[file_error_idx]};
            std::println("{}: {} failed (Windows error {})",
                         strings_.view(file_err.id),
                         file_err.code.operation,
                         file_err.code.code);
            ++file_error_idx;
        } else {
            std::println(stderr, "[{}, {}] {}", error.severity(), error.kind(), err_msg);
        }
    }
}
}
