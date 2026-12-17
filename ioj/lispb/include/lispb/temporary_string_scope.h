#pragma once

#include <lispb/strings.h>

namespace lispb {

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
class TemporaryStringScope {
  public:
    explicit TemporaryStringScope(Strings& strings)
        : strings_{strings}
        , previous_{strings.temporary_} {
        strings_.temporary_ = true;
    }

    ~TemporaryStringScope() { strings_.temporary_ = previous_; }
    TemporaryStringScope(TemporaryStringScope const&) = delete;
    auto operator=(TemporaryStringScope const&) -> TemporaryStringScope& = delete;

  private:
    Strings& strings_;
    bool previous_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

}
