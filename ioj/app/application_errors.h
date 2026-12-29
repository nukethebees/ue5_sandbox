#pragma once

#include "app/application_error.h"
#include <ioj/enum_strings.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <cstdio>
#include <print>
#include <string_view>

namespace ioj {
class ApplicationErrors {
  public:
    auto add(ApplicationErrorKind kind, ApplicationErrorSeverity severity, std::string_view message)
        -> ErrorHandle {
        auto const handle{ErrorHandle{errors_.size()}};
        errors_.emplace_back(kind, severity, strings_.intern(message));
        return handle;
    }

    auto warn(ApplicationErrorKind kind, std::string_view message) -> ErrorHandle {
        return add(kind, ApplicationErrorSeverity::Warning, message);
    }

    auto fatal(ApplicationErrorKind kind, std::string_view message) -> ErrorHandle {
        return add(kind, ApplicationErrorSeverity::Fatal, message);
    }

    auto message(ErrorHandle handle) const -> std::string_view {
        return message(errors_[handle.value()]);
    }

    auto message(ApplicationError const& error) const -> std::string_view {
        return strings_.view(error.message());
    }

    auto has_fatal() -> bool {
        while (checked_ < errors_.size()) {
            if (errors_[checked_].severity() == ApplicationErrorSeverity::Fatal) {
                return true;
            }
            ++checked_;
        }
        return false;
    }

    void report() const {
        for (auto const& error : errors_) {
            if (error.severity() == ApplicationErrorSeverity::Warning) {
                std::println(stderr, "{}", message(error));
                continue;
            }

            std::println(stderr, "[{}] {}", to_string(error.kind()), message(error));
        }
    }

  private:
    Strings strings_;
    VirtualArray<ApplicationError> errors_;
    VirtualArray<ApplicationError>::size_type checked_{};
};
}
