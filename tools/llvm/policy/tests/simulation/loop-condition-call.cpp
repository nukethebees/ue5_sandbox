bool ready();

void run() {
    for (; ready();) { // expected-warning {{function calls do not belong in C-style for-loop conditions}}
    }
}
