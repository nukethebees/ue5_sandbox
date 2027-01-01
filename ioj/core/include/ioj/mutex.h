#pragma once

#include <cstddef>

namespace ioj {
class Mutex {
  public:
    Mutex() noexcept;

    Mutex(Mutex const&) = delete;
    Mutex(Mutex&&) = delete;
    auto operator=(Mutex const&) -> Mutex& = delete;
    auto operator=(Mutex&&) -> Mutex& = delete;

    void lock() noexcept;
    void unlock() noexcept;

  private:
    alignas(void*) std::byte storage_[sizeof(void*)];
};

class [[nodiscard]] LockGuard {
  public:
    explicit LockGuard(Mutex& mutex) noexcept
        : mutex_{mutex} {
        mutex_.lock();
    }

    ~LockGuard() noexcept { mutex_.unlock(); }

    LockGuard(LockGuard const&) = delete;
    LockGuard(LockGuard&&) = delete;
    auto operator=(LockGuard const&) -> LockGuard& = delete;
    auto operator=(LockGuard&&) -> LockGuard& = delete;

  private:
    Mutex& mutex_;
};
}
