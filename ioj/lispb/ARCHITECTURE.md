# LispB compiler architecture

```mermaid
flowchart LR
    Source --> Lexer --> Tokens["Typed token columns"]
    Tokens --> Parser --> AST["Forms"]
    AST --> Evaluator["Evaluator per project load or entry analysis"] --> Declarations["Expanded declarations and bindings"]
    Declarations --> Analysis["Semantic analysis"] --> Models["Validated domain models"]
    Models --> Lowering --> IR["C++ files"]
    IR --> Generation --> Artifacts["Text artifacts"]
    Artifacts --> Comparison["Compare with files and inventories"]
    Artifacts --> Publication["Publish files and update inventories"]
```

| Stage | Contract |
| --- | --- |
| Lexer | Sole owner of character classification and literal decoding. Cache the generated `LanguageKeyword` classification alongside spelling and source spans; bare words remain symbol tokens. |
| Parser | Sole constructor of source syntax from tokens. |
| Evaluation | Own binding resolution, evaluation and macro expansion. Expansion uses the parser's typed representation and preserves provenance. |
| Analysis | Interpret evaluated declarations and validate domain models for the complete selected entry before lowering. Domain forms belong here. |
| Lowering | Construct target IR. |
| Generation | Render IR to text and own C++ literal syntax and suffixes. Resolve and validate documentation roots for the selected entry before rendering its reference. |
| Publication | Record one compilation entry per output path. Reject competing claims across overlapping output roots and preserve other entries' files during partial rebuilds. |

## Domain models and outputs

```mermaid
flowchart LR
    A[Parsed forms] --> E[Macro expansion]
    E --> D[Declaration analysis]
    D --> S[Resolved schema types]
    D --> W[Widget document]
    S --> C[Typed C++ IR]
    W --> C
    C --> R[C++ source]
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

* `record` and `packed-record` share a record definition. Layout resolution computes logical widths
  and offsets before C++ lowering chooses accessors for the resolved placements.
* Table nesting follows resolved by-value table references. A single lowering pass emits the owner,
  layout and views with the same column names.

* Define all fixed language spellings in one generated `LanguageKeyword : std::uint16_t` enum.
  Consumers use cached keywords and generated groups for contextual restrictions. Open identifiers
  and metadata-owned property names remain strings. Packed declaration and module handles
  store keyword tags with compile-time checks that their allowed values fit eight bits.
* Emit compiler-owned symbols through typed CppIR and its scope-aware renderer. Do not bypass resolution
  with qualified names in text or local namespace stripping. Opaque text is for authored C++ or syntax
  the IR cannot express.
* Keep generated code simple and debuggable. Reuse column packs for repetitive typed SoA operations
  when this reduces total code; emit schema-specific behavior explicitly. Avoid additional type
  description systems or elaborate template frameworks.

[Authoring and compiler commands](README.md)
