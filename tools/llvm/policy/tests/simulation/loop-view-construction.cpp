#include <span>

void run(bool active) {
    while (active) {
        std::span<int> view{}; // expected-warning {{view is constructed inside a loop}}
    }
}
