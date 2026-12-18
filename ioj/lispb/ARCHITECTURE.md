# LispB compiler architecture

```mermaid
flowchart LR
    Project --> Closure["Ordered import closure"]
    Closure --> Lexer --> Parser --> Forms
    Forms --> Evaluation["Expansion and classified bindings"]
    Evaluation --> Syntax["Classified declarations and checked properties"]
    Syntax --> Registration["Register type IDs by kind and row"]
    Registration --> Types["Resolve every declaration"]
    Types --> Order["Aggregate dependency order"]
    Order --> Graph["TypeGraph with packed layouts"]
    Types --> Semantic["SemanticModel"]
    Types --> Binding["Bind output names to logical IDs"]
    Binding --> Requests["C++ mappings, headers and settings"]
    Binding --> Path["Constructor path"]
    Graph & Semantic --> Scheme["Scheme and documentation"]
    Path --> Scheme
    Graph & Semantic --> Export["C++ export"]
    Requests --> Export
    Export --> Lowering
    Graph & Semantic --> Lowering
    Lowering --> IR["Typed C++ IR"]
    IR --> Generation --> Formatting --> Artifacts["Text artifacts"]
    Artifacts --> Comparison["Compare with files and inventories"]
    Artifacts --> Publication["Publish files and update inventories"]
```

| Stage | Contract |
| --- | --- |
| Lexer | Sole owner of character classification and literal decoding. Cache the generated `LanguageKeyword` classification alongside spelling and source spans; bare words remain symbol tokens. |
| Parser | Sole constructor of source syntax from tokens. |
| Evaluation | Bind local declarations and explicitly imported names per file. Collect output requests once per reachable file and exports. |
| Schema analysis | Classify nested declarations while checking properties. Evaluate each initializer for its destination. |
| Semantic resolution | Bind every declaration regardless of output selection. Check enum codes, tag coverage, groups, append columns and body references. |
| Type graph | Own type registration, names, declarations, resolved tables and packed layouts indexed by `TypeId`. |
| Semantic model | Own declarations indexed by their individual IDs, initializer values and resolved setting paths. Both models use logical IDs for relationships. |
| Output binding | Resolve imported and local names to logical IDs. Preserve request order within headers and settings. |
| Layout | Consume acyclic aggregate order. Calculate widths before flattening and bind packed fields to validated placement ranges. |
| C++ export | Resolve representations, ownership, generated names, includes, forward declarations and definition order. Build packed accessors and check reader requirements. |
| Lowering | Consume the completed export, immutable type graph and semantic model. Decorate interned C++ types in the context of each use and build typed IR. |
| Generation | Render IR to text and own C++ literal syntax and suffixes. Resolve and validate documentation roots for the selected entry before rendering its reference. |
| Publication | Record one compilation entry per output path. Reject competing claims across overlapping output roots and preserve other entries' files during partial rebuilds. |

## Ownership and diagnostics

```mermaid
flowchart TD
    Compiler --> Strings["Interned strings for the compiler lifetime"]
    Compiler --> Sources
    Sources --> Overlays["Unsaved overlays for the compiler lifetime"]
    Sources --> Records["Source records and line offsets"]
    Compiler --> Expansions["MacroExpansions"]
    Compiler --> Diagnostics
    Expansions --> Reset["Clear before each compile"]
    Diagnostics --> Reset
    Records --> Reset
    Reset --> Load["Load each source from its overlay or disk"]
    Overlays --> Load
    Load --> Local["Compilation files, tokens, forms and evaluator"]
    Local --> ResultData["AnalyzedSchema"]
    ResultData --> Graph["Immutable TypeGraph"]
    ResultData --> Semantic["Immutable SemanticModel"]
    ResultData --> Requests["Bound C++ requests"]
    ResultData -->|Constructor path| Scheme
    Requests -->|Move file options| Export
    Graph & Semantic --> Export["C++ representations and emission decisions"]
    Graph & Semantic --> Scheme["Scheme and documentation"]
    Project -->|Documentation requests| Scheme
    Export --> IR["C++ IR"]
    Graph & Semantic --> IR
    IR -->|Move out| Result["Caller owns artifacts and publication options"]
```

Tokens, forms, unresolved names and evaluator bindings expire when `Compiler::analyze` returns.
Each exported header owns its file options, include path, definition order and forward declarations.
Diagnostics, source file IDs, spans and macro expansion records remain valid until the next
compilation reset. Interned strings and unsaved overlays survive the reset.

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
    Domains["Integer and enum domains"] --> Cases["Ordered cases with enumerator IDs and codes"]
    Cases --> Layout["Placements and guards"]
    Fields["Direct members and visible field paths"] --> Groups["Group names and ordered fields"]
    Fields --> Accessors["Accessor groups by enum ID"]
    Layout --> Bind["C++ visibility, accessors and factory inputs"]
    Groups --> Bind
    Accessors --> Bind
    Bind --> IR["C++ IR"]
    Fields --> Settings["Bound settings and controls"] --> IR
    Fields --> Keys["Constructor positions, defaults and reader flags"]
    Keys --> Readers["Readers, constructors and documentation"]
    Defaults["Representable C++ initializers"] --> IR
    Columns["Column paths and ordered mask members"] --> Tables["Bound append columns and body references"] --> Views["Owner and view methods"] --> IR
```

* Define all fixed language spellings in one generated `LanguageKeyword : std::uint16_t` enum.
  Consumers use cached keywords and generated groups for contextual restrictions. Open identifiers
  and metadata-owned property names remain strings. Logical type IDs
  store keyword tags with compile-time checks that their allowed values fit eight bits.
* Emit compiler-owned symbols through typed CppIR and its scope-aware renderer. Do not bypass resolution
  with qualified names in text or local namespace stripping. Opaque text is for authored C++ or syntax
  the IR cannot express.
* Keep generated code simple and debuggable. Reuse column packs for repetitive typed SoA operations
  when this reduces total code; emit schema-specific behavior explicitly. Avoid additional type
  description systems or elaborate template frameworks.

[Authoring and compiler commands](README.md)
