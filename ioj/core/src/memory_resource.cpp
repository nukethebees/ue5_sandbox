#include <ioj/memory/memory_resource.h>

#include <bit>
#include <cassert>
#include <new>

namespace ioj::memory {
namespace {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
class NewDeleteResource final : public MemoryResource {
  public:
    [[nodiscard]] auto allocate(std::size_t const bytes, std::size_t const alignment) noexcept
        -> void* override {
        assert(std::has_single_bit(alignment));

        if (alignment <= __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            return ::operator new(bytes, std::nothrow);
        }

        return ::operator new(bytes, std::align_val_t{alignment}, std::nothrow);
    }

    void deallocate(void* data, std::size_t, std::size_t const alignment) noexcept override {
        assert(std::has_single_bit(alignment));

        if (alignment <= __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            ::operator delete(data);
        } else {
            ::operator delete(data, std::align_val_t{alignment});
        }
    }
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

auto new_delete_resource() noexcept -> MemoryResource& {
    static NewDeleteResource resource;
    return resource;
}
}
