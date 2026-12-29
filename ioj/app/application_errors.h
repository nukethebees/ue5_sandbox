#pragma once

#include "app/application_error.h"
#include <ioj/enum_strings.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <print>
#include <span>
#include <string_view>

namespace ioj {
using ApplicationResult = std::expected<void, ErrorHandle>;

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

    auto pending() const -> std::span<ApplicationError const> {
        return std::span{errors_}.subspan(addressed_);
    }

    void acknowledge(std::size_t count) {
        assert(count <= pending().size());
        addressed_ += count;
    }

    auto report_pending() -> ApplicationResult {
        auto const batch{pending()};
        ApplicationResult result;
        for (std::size_t i{}; i < batch.size(); ++i) {
            auto const& error{batch[i]};
            if (error.severity() == ApplicationErrorSeverity::Warning) {
                std::println(stderr, "{}", message(error));
                continue;
            }

            std::println(stderr, "[{}] {}", to_string(error.kind()), message(error));
            if (result) {
                result = std::unexpected{
                    ErrorHandle{static_cast<ErrorHandle::value_type>(addressed_ + i)}};
            }
        }

        acknowledge(batch.size());
        return result;
    }

  private:
    Strings strings_;
    VirtualArray<ApplicationError> errors_;
    std::size_t addressed_{};
};
}
