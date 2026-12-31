#include <span>

std::span<int> view();

void run(bool active) {
    while (active) {
        view(); // expected-warning {{view accessor is called inside a loop}}
    }
}
