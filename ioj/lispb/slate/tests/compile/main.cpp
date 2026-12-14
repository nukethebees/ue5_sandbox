#include "support.h"

#include <cstdio>
#include <memory>
#include <print>

#include "CompileSmoke/Host.slate.generated.h"

namespace {

struct CopyOnlyCallback {
    explicit CopyOnlyCallback(int& copies)
        : copies_{copies} {}
    CopyOnlyCallback(CopyOnlyCallback const& other)
        : copies_{other.copies_} {
        ++copies_;
    }
    CopyOnlyCallback(CopyOnlyCallback&&) = delete;
    auto operator()() -> int { return 31; }
  private:
    int& copies_;
};

}

auto main() -> int {
    CompileSmoke::Host host;
    SlateGenerated::CompileSmoke::HostBuilder builder{host};
    int failures{};
    auto const check{[&](bool passed, char const* message) {
        if (!passed) {
            std::println(stderr, "{}", message);
            ++failures;
        }
    }};

    auto callback{[value = std::make_unique<int>(23)] { return *value; }};
    auto widget{builder.callback(std::move(callback))};
    check(widget.invoke() == 23, "Builder must forward a move-only callback");
    auto child{builder.existing(std::move(widget))};
    check(child.invoke() == 23, "Builder must forward a move-only existing widget");

    int copies{};
    CopyOnlyCallback copy_only{copies};
    auto copied{builder.callback(copy_only)};
    check(copied.invoke() == 31 && copies == 1, "Lvalue callback must be copied, not moved");

    auto member{builder.member()};
    check(member.invoke() == 1, "Friend builder must bind the private callback");

    return failures == 0 ? 0 : 1;
}
