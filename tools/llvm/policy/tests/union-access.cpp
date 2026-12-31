union Value {
    int number;
};

int read(Value const& value) {
    return value.number; // expected-warning {{union member access requires explicit approval}}
}
