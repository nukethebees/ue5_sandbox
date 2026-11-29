#pragma once

#include "player/application_work.h"
#include <ioj/enum_strings.h>
#include <ioj/require.h>

#include <cstdint>
#include <cstdio>
#include <expected>
#include <print>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
using ApplicationResult = std::expected<void, ErrorHandle>;

class ApplicationErrors {
  public:
    auto add(ApplicationError reason, std::string&& message) -> ErrorHandle {
        auto const index{messages_.size()};
        require(index <= ErrorHandle::value_layout.value_mask,
                "Application error index exceeds its packed field");

        if (index == reasons_.capacity()) {
            reasons_.reserve(index * 2 + 1);
        }

        messages_.push_back(std::move(message));
        reasons_.push_back(reason);
        return ErrorHandle{static_cast<std::uint32_t>(index)};
    }

    auto message(ErrorHandle handle) const -> std::string const& {
        return messages_[handle.value()];
    }

    auto reason(ErrorHandle handle) const -> ApplicationError { return reasons_[handle.value()]; }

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
    std::vector<std::string> messages_;
    std::vector<ApplicationError> reasons_;
    std::vector<ErrorHandle> additional_failures_;
};
}
