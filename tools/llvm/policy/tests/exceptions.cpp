void fail() {
    throw 1; // expected-warning {{exception handling requires explicit approval}}
}
