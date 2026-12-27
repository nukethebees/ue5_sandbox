#ifndef IOJ_NATIVE_POLICY_ACTIVE
#error "Rebuild the policy compiler to provide IOJ_NATIVE_POLICY_ACTIVE"
#endif
#if !__has_warning("-Wioj-naming")
#error "Rebuild the policy compiler to provide -Wioj-naming"
#endif
#if !__has_warning("-Wioj-restricted-types") || !__has_warning("-Wioj-restricted-functions") ||     \
    !__has_warning("-Wioj-restricted-variables") || !__has_warning("-Wioj-restricted-includes")
#error "Rebuild the policy compiler to provide all four -Wioj-restricted-* warning groups"
#endif

struct NativePolicyProbe {
    int value;
};
