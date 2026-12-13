#pragma once

#include <string_view>

namespace ioj::testing {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
template <typename Input, typename Expected>
struct TestCase {
    std::string_view name;
    Input input;
    Expected expected;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
