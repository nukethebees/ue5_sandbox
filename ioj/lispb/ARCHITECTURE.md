# LispB compiler architecture

```mermaid
flowchart LR
    Source --> Lexer --> Tokens["Typed token columns"]
    Tokens --> Parser --> AST["Syntax forms"]
    AST --> Evaluator --> Declarations["Expanded declarations and bindings"]
    Declarations --> Analysis["Semantic analysis"] --> Models["Validated domain models"]
    Models --> Lowering --> IR["C++ files and material graphs"]
    IR --> Generation --> Artifacts["Text and binary artifacts"]
    Artifacts --> Comparison["Compare with files and inventories"]
    Artifacts --> Publication["Publish files and update inventories"]
```

| Stage | Contract |
| --- | --- |
| Lexer | Sole owner of character classification and literal decoding. Cache the generated `LanguageKeyword` classification alongside spelling and source spans; bare words remain symbol tokens. |
| Parser | Sole constructor of source syntax from tokens. |
| Evaluation | Own binding resolution, evaluation and macro expansion. Expansion uses the parser's typed representation and preserves provenance. |
| Analysis | Interpret evaluated declarations and validate domain models for the complete selected entry before lowering. Domain forms belong here. |
| Lowering | Construct target IR; materials already have the validated graph needed by the binary writer. |
| Generation | Render IR to text/binary; own C++ literal syntax and suffixes. |
| Publication | Own destination files, comparison and inventories, recording defining declarations and selecting entries so shared outputs survive partial rebuilds. |

## Domain models and outputs

```mermaid
flowchart LR
    A[Parsed forms] --> E[Macro expansion]
    E --> D[Declaration analysis]
    D --> S[Resolved schema types]
    D --> K[Kernel operations and variants]
    D --> W[Widget document]
    D --> N[Checked node construction]
    N --> V[Cross-graph validation]
    V --> M[ValidatedMaterial]
    S --> C[Typed C++ IR]
    K --> C
    W --> C
    C --> R[C++ source]
    M --> B[Compiled material binary]
```

Pass typed values/handles without repeating earlier stages. Never reinterpret numeric spelling downstream;
analysis may convert typed payloads for its domain. Foreign-language text, intentional string operations,
diagnostics and output rendering may operate on strings.

## Values and provenance

```mermaid
flowchart LR
    F[Source FormId] --> E[Evaluator]
    E --> V[ValueId]
    V --> P[Origin FormId]
    V --> N[Integer, float, boolean or string payload]
    V --> Q[Syntax FormId]
    Q --> H[Target expression handler]
    N --> D[Domain model]
    H --> D
    D --> I[Target IR]
```

Evaluated handles identify a kind and payload index; parallel origins identify producing expressions.
Expansion retains integer, float32, float64, boolean and string payloads and computation spans.

## Code generation

* Define all fixed language spellings in one generated `LanguageKeyword : std::uint16_t` enum.
  Consumers use cached keywords and generated groups for contextual restrictions. Open identifiers
  and metadata-owned property names remain strings. Packed declaration, module and operation handles
  store keyword tags with compile-time checks that their allowed values fit eight bits.
* Material factories establish node invariants and return the first error through explicit results.
  Finalization checks cross-graph relationships once and produces an owning `ValidatedMaterial`.
  Serialization and emission consume const validated graphs with explicit string storage. Binding
  names belong to the analyzer; named input types are derived from their edges.
* Material artifact version 8 stores keywords as little-endian 16-bit values and only active node
  and parameter payloads. Keyword assignments remain stable; removed values leave holes.
* Emit compiler-owned symbols through typed CppIR and its scope-aware renderer. Do not bypass resolution
  with qualified names in text or local namespace stripping. Opaque text is for authored C++ or syntax
  the IR cannot express.
* Keep generated code simple and debuggable. Reuse column packs for repetitive typed SoA operations
  when this reduces total code; emit schema-specific behavior explicitly. Avoid additional type
  description systems or elaborate template frameworks.

[Authoring and compiler commands](README.md)
