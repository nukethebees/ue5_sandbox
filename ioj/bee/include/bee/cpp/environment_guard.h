#pragma once
#include <bee/cpp/environment_id.h>

namespace bee::cpp {
// Select one environment for a lexical emission region, then restore its caller's environment.
class EnvironmentGuard {
  public:
    EnvironmentGuard(EnvironmentId& current, EnvironmentId next);
    ~EnvironmentGuard();
    EnvironmentGuard(EnvironmentGuard const&) = delete;
    auto operator=(EnvironmentGuard const&) -> EnvironmentGuard& = delete;

  private:
    EnvironmentId& current_;
    EnvironmentId previous_;
};
}
