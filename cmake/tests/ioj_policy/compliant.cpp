#ifndef IOJ_NATIVE_POLICY_ACTIVE
#error "Rebuild the policy compiler to provide IOJ_NATIVE_POLICY_ACTIVE"
#endif
#if !__has_warning("-Wioj-naming")
#error "Rebuild the policy compiler to provide -Wioj-naming"
#endif

struct NativePolicyProbe {
    int value;
};
