#pragma once

namespace ioj::profiling {
class ExecutableLifetime {
  public:
    explicit ExecutableLifetime(bool requested);
    ~ExecutableLifetime();

    ExecutableLifetime(ExecutableLifetime const&) = delete;
    auto operator=(ExecutableLifetime const&) -> ExecutableLifetime& = delete;
};
}
