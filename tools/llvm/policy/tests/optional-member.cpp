#include <optional>

struct State {
    std::optional<int> value; // expected-warning {{std::optional data members require explicit approval}}
};
