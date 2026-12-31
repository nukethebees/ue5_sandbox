#pragma once

namespace ioj::profiling {
class ExecutableLifetime {
  public:
    explicit ExecutableLifetime(bool requested) noexcept;
    ~ExecutableLifetime() noexcept;

    ExecutableLifetime(ExecutableLifetime const&) noexcept = delete;
    auto operator=(ExecutableLifetime const&) noexcept -> ExecutableLifetime& = delete;
};
}
