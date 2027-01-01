#include <ioj/mutex.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <new>

namespace ioj {
namespace {
auto native_lock(std::byte* storage) noexcept -> SRWLOCK* {
    return std::launder(reinterpret_cast<SRWLOCK*>(storage));
}
}

Mutex::Mutex() noexcept {
    static_assert(sizeof(storage_) == sizeof(SRWLOCK));
    static_assert(alignof(Mutex) == alignof(SRWLOCK));
    ::new (storage_) SRWLOCK SRWLOCK_INIT;
}

void Mutex::lock() noexcept {
    AcquireSRWLockExclusive(native_lock(storage_));
}

void Mutex::unlock() noexcept {
    ReleaseSRWLockExclusive(native_lock(storage_));
}
}
