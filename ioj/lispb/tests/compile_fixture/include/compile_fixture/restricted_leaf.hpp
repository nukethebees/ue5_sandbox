#pragma once

struct RestrictedLeaf {
#if defined(CODEGEN_BAD_DEFAULT)
    RestrictedLeaf() noexcept(false) {}
#else
    RestrictedLeaf() noexcept = default;
#endif
    int value{};
};
