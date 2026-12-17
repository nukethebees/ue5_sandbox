# LispB compiler architecture

```mermaid
flowchart LR
    Project --> Closure["Dependency order including registry"]
    Closure --> Source["Load all sources"] --> Lexer["Scan all files"] --> Tokens["Typed token columns"]
    Tokens --> Parser --> AST["Forms"]
    AST --> Evaluator["Evaluate in dependency order"] --> Registry --> Declarations["Expanded declarations and bindings"]
    Declarations --> Analysis["Semantic analysis"] --> Models["Validated domain models"]
    Models --> Lowering --> IR["C++ files"]
    IR --> Generation --> Formatting --> Artifacts["Text artifacts"]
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

## Ownership and diagnostics

```mermaid
flowchart TD
    Compiler --> Retained["Project strings, sources and overlays"]
    Compiler --> Reset["Diagnostics, expansions and temporary strings"]
    Reset -->|Clear before each compile| Refresh["Refresh disk sources"]
    Refresh --> Local["Compilation files, tokens, forms and evaluator"]
    Local --> Semantic["Declarations, C++ types, registry, manifest and graph"]
    Semantic --> IR["C++ IR"]
    IR -->|Move out| Result["Caller owns artifacts and publication options"]
```

`Compiler::compile` owns the passes and their intermediate stores. Diagnostics remain readable
after the stages end and until reset. Spans refer to retained sources and macro expansion records.

```mermaid
flowchart LR
    Kind["Generated kind and payload group"] --> Write["Record typed arguments"]
    Write --> Metadata["Kind, severity, span and earlier cause ID"]
    Write --> Streams["Separate streams for interned text, keywords and each numeric type"]
    Metadata --> Reader["Insertion order, one cursor per stream"]
    Streams --> Reader
    Kind --> Reader
    Reader --> Display["Checked display format"]
    Display --> Roots["Independent diagnostics and contexts"]
    Roots -->|Follow causes once| CLI
```

```mermaid
flowchart TD
    Pass -->|Value| Ok["ok&lt;Result&gt;"]
    Pass -->|Error| Failure["FailureId"]
    Failure --> Check["RETURN_IF_ERROR"]
    Status["DiagnosticId"] -->|Nonzero| Check
    Check -->|Result is DiagnosticId| Id["Original diagnostic ID"]
    Check -->|Result is ErrorOr| Err["err&lt;Result&gt; with original FailureId"]
```

`ErrorOr<T>` carries a value or a constrained nonzero failure. Constructing a failure from
zero terminates through `ioj::require`. Propagation uses the enclosing function or lambda’s local
`Result` alias and evaluates its argument once. Recovery loops return
their first error after recording independent failures.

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

```mermaid
flowchart LR
    Integers["Registered and generated integers"] --> Domains
    Enums["Codes, aliases, groups and live values"] --> Domains
    Widths["Authored widths 1–64"] --> Domains["Domain sufficiency and inferred widths"]
    Domains --> Layout["Packed placements and independent accessors"]
    Fields["Ordered record fields indexed by name"] --> Groups["Ordered group paths"]
    Groups --> Layout
    Fields --> Settings["Bound settings and controls"] --> IR
    Fields --> Keys["Validated Scheme keys and defaults"]
    Keys --> Readers["Readers, constructors and documentation"]
    Layout --> IR["C++ IR"]
    Defaults["Representable C++ initializers"] --> IR
    Columns["Direct and flattened column paths"] --> Tables["Bound append columns and body references"] --> Views["Owner and view methods"] --> IR
```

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
