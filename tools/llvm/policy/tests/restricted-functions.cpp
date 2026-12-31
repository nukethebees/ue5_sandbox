#include <cstdlib>

void run() {
    std::system(nullptr); // expected-warning {{use of function}}
}
