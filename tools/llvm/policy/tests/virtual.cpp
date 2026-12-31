struct Base {
    virtual void run(); // expected-warning {{virtual functions require explicit approval}}
};
