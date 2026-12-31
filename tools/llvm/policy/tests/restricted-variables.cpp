#include <iostream>

auto& output{std::cout}; // expected-warning {{use of variable 'std::cout'}}
