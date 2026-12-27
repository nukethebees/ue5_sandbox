# Ioj policy plugin

```mermaid
flowchart LR
    JSON["restrictions.json"] -->|configure dependency| Build["CMake · ioj and LispB host"]
    Build -->|config + config-sha256| Driver["Clang with -add-plugin ioj-policy"]
    Audit["Audit or self-audit · syntax-only"] -->|current config| Driver
    Driver --> Action["PolicyAction · validate and index"]
    JSON -->|read once per translation unit| Action
    Action -->|move PolicyOptions| Consumer["PolicyConsumer"]
    Consumer -->|owns| Context["PolicyContext"]
    Context -->|owns| Config["PolicyRestrictions"]
    Config --> Names["Type, factory, function and variable indexes"]
    Config --> Includes["Exact include spellings"]
    Consumer --> Visitor["PolicyVisitor · one AST traversal"]
    PP["Preprocessor callbacks"] --> Boundaries["SourceBoundaries"]
    Visitor --> Boundaries
    Visitor --> Types["RestrictedTypes"]
    Visitor --> Sim["SimulationPolicy"]
    Boundaries --> Context
    Visitor --> Context
    Types --> Context
    Sim --> Context
    Context --> Diag["Clang diagnostics"]
    Tables["IOJ TableGen definitions"] --> Diag
```

- **Lifetime.** The driver links the action statically. Explicit activation defines `IOJ_NATIVE_POLICY_ACTIVE` as `1` during preprocessing and runs the visitor before the main action on the same AST, preserving Clang's ability to release it before backend optimization. [PolicyAction.hpp](PolicyAction.hpp)
- **Source ownership.** File ownership is cached by Clang `FileID`. Include and macro callbacks identify external subtrees containing first-party declarations. Unity builds retain the subsystem of their included source. The consumer checks local template instantiations originating in a PCH.
- **Lookup.** [PolicyRestrictions](PolicyRestrictions.hpp) indexes candidates by unqualified identifier, then compares stored namespace components with declaration contexts. Include callbacks retain the matched index and location for deferred reporting.
- **Type masks.** The first 63 bits follow JSON array order. Factories select their associated type bit. The loader resolves masks for narrow `std::regex` and double-precision math once. Missing entries give zero masks. Bit 63 always represents unions, including aliases such as `SDL_Event`.
- **Analysis.** Restricted-type inspection caches completed classifications. External provenance follows local values through copies and implicit conversions until mutation. Simulation rules use the current loop region. Use `-ftime-trace` to inspect traversal, classification, provenance and diagnostics.
- **Diagnostics.** The context deduplicates by diagnostic ID, configured index, spelling file and offset. Different restricted names can share one location. Clang applies warning flags and scoped pragmas. [Warning groups](IojDiagnosticGroups.td) · [Diagnostics](IojDiagnosticFrontendKinds.td)
- **Invalidation.** [CMake](../../../cmake/policy.cmake) passes the configuration to both probes. Policy-enabled C++ commands carry its SHA-256 alongside the compiler fingerprint so JSON edits invalidate object, PCH and compiler-cache entries. The loader verifies the supplied digest against the bytes it parses. PCH wrappers preserve first-party header ownership.
- **Replay.** [Audits](audit.py) discard captured configuration paths and digests and pass the current repository path once. Self-audits select every plugin implementation source.

[Ioj C++ policy](../../../docs/ioj-policy.md) · [Compiler maintenance](../README.md)
