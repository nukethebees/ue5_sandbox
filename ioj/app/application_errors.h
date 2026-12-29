#pragma once

#include "app/application_command.h"
#include "app/application_error.h"
#include <ioj/enum_strings.h>
#include <ioj/require.h>
#include <ioj/virtual_array.h>

#include <cstdio>
#include <expected>
#include <print>
#include <string>
#include <utility>

namespace ioj {
using ApplicationResult = std::expected<void, ErrorHandle>;

class ApplicationErrors {
    struct Entry {
        ApplicationError reason;
        std::string message;
    };

  public:
    auto add(ApplicationError reason, std::string&& message) -> ErrorHandle {
        auto const index{errors_.size()};
        require(ErrorHandle::is_valid_value(index),
                "Application error index exceeds its packed field");

        errors_.push_back({reason, std::move(message)});
        return ErrorHandle{index};
    }

    auto message(ErrorHandle handle) const -> std::string const& {
        return errors_[handle.value()].message;
    }

    auto reason(ErrorHandle handle) const -> ApplicationError {
        return errors_[handle.value()].reason;
    }

    void include_failure(ApplicationResult& primary, ApplicationResult next) {
        if (next) {
            return;
        }
        if (primary) {
            primary = next;
        } else {
            additional_failures_.push_back(next.error());
        }
    }

    void print_fatal(ErrorHandle primary) const {
        auto const print = [this](ErrorHandle handle) {
            std::println(stderr, "[{}] {}", to_string(reason(handle)), message(handle));
        };
        print(primary);
        for (auto const failure : additional_failures_) {
            print(failure);
        }
    }

  private:
    VirtualArray<Entry> errors_;
    VirtualArray<ErrorHandle> additional_failures_;
};
}
