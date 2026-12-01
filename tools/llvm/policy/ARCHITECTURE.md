# Native policy plugin

```mermaid
flowchart LR
    Build["Native CMake target"] --> Driver["Clang with -add-plugin ioj-policy"]
    Audit["coj policy · syntax-only"] --> Driver
    Driver --> Action["PolicyAction"]
    Action --> Consumer["PolicyConsumer"]
    Consumer --> Visitor["PolicyVisitor · one AST traversal"]
    PP["Preprocessor callbacks"] --> Boundaries["SourceBoundaries"]
    Visitor --> Boundaries
    Visitor --> Types["RestrictedTypes"]
    Visitor --> Sim["SimulationPolicy"]
    Visitor --> Context["PolicyContext"]
    Types --> Context
    Sim --> Context
    Context --> Diag["Clang diagnostics"]
    Tables["IOJ TableGen definitions"] --> Diag
```

- **Lifetime.** The driver links the action statically. Explicit activation defines `IOJ_NATIVE_POLICY_ACTIVE` as `1` during preprocessing and runs the visitor before the main action on the same AST, preserving Clang's ability to release it before backend optimization. [PolicyAction.hpp](PolicyAction.hpp)
- **Ownership.** File ownership is cached by Clang `FileID`. Include and macro callbacks identify external subtrees containing first-party declarations. Unity builds retain the subsystem of their included source. The consumer checks local template instantiations originating in a PCH.
- **Rules.** Restricted-type inspection caches a bitmask per written type. External provenance follows local values and is invalidated by mutation. Simulation rules use the current loop region. Use `-ftime-trace` to inspect traversal, classification, provenance and diagnostics.
- **Diagnostics.** The visitor reports built-in diagnostic IDs at their source locations. Clang applies warning flags and scoped diagnostic pragmas. The context deduplicates by rule and location. [Warning groups](IojDiagnosticGroups.td) · [Diagnostics](IojDiagnosticFrontendKinds.td)
- **Changes from clang-tidy.** Layout exemptions follow the resolved file path. Union access includes typedefs such as `SDL_Event`. An implicit conversion at an API boundary preserves the distinction between a library-supplied value and a restricted value constructed by our code.
- **Build integration.** CMake checks a compliant and a violating translation unit. The compiler fingerprint invalidates affected objects and PCHs when Clang changes. Policy-enabled PCH wrappers preserve first-party header ownership. [CMake integration](../../../cmake/native_policy.cmake)

[Native C++ policy](../../../docs/native-policy.md) · [Compiler maintenance](../README.md)
