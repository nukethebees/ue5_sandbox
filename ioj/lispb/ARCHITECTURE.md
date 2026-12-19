# LispB compiler architecture

```mermaid
flowchart LR
    CMake --> CLI --> CompilationFiles
    CompilationFiles --> Lexer --> Parser --> Forms
    Forms --> Definitions["Bind values and macros and record imports"]
    Definitions --> Evaluation["Evaluate values and expand macros"]
    Evaluation --> Registration["Bind declarations and register type IDs"]
    Registration --> Imports["Check imported names against completed bindings"]
    Imports --> Types["Resolve every declaration"]
    Types --> Order["Check aggregate cycles and compute widths"]
    Order --> Graph["TypeGraph with logical widths"]
    Types --> Semantic["SemanticModel"]
    Graph --> Binding["Bind output names to logical IDs"]
    Binding --> Requests["C++ mappings, headers and posts"]
    Binding --> S7["S7Exports"]
    Graph & S7 --> Scheme["Scheme constructors"]
    Graph & S7 --> Reference["Scheme reference"]
    Graph & Semantic --> Export["C++ export"]
    Requests --> Export
    Export -->|Validated requests and representations| Lowering["Lower each declaration once"]
    Graph & Semantic --> Lowering
    Lowering --> Visit["Visit required definitions across headers"]
    Visit -->|Unvisited| Lowering
    Visit -->|Active| Cycle["Report qualified definition cycle"]
    Visit -->|Requirements complete| Append["Append emission to owning header"]
    Append --> Assembly["Assemble headers with forward declarations"]
    Assembly & S7 --> Readers[Native S7 schemas and readers] --> IR
    Assembly --> IR["Typed C++ IR"]
    IR --> Generation --> Formatting --> Artifacts["Text artifacts"]
    Artifacts --> Comparison["Compare with files on disk"]
    Comparison -->|Check| Report["Report missing or changed files"]
    Comparison -->|Compile| Publication["Write missing or changed files"]
```

| Stage | Contract |
| --- | --- |
| Lexer | Sole owner of character classification and literal decoding. Cache the generated `LanguageKeyword` classification alongside spelling and source spans; bare words remain symbol tokens. |
| Parser | Sole constructor of source syntax from tokens. |
| Inputs | `SourceFileId` indexes `CompilationFiles` directly, starting at zero. Intern all exact filename stems before lexing. |
| Imports | Record the consumer, provider and explicit name once. Lookup searches local bindings first, then the named provider's own bindings. Check missing and conflicting names after registering macro-generated declarations. |
| Schema analysis | Classify nested declarations while checking properties. Evaluate each initializer for its destination. |
| Semantic resolution | Bind every declaration regardless of output selection. Check enum codes, tag coverage, enum groups and table columns. |
| Type graph | Own registered types, names, declaration ranges, record members, ordered constructor member IDs and logical widths. `TypeId::index()` gives the zero-based row within a declaration kind. `TypeGraph::index()` maps it to a zero-based graph-wide slot. |
| Semantic model | Own initializer payloads indexed by the initializers in the type graph. |
| Output binding | Resolve imported and local names to logical IDs. Bind posts to type IDs without claiming export ownership. |
| S7 export | Bind after logical resolution. Store type IDs, optional tag overrides, flags, reader includes and field ranges in parallel columns. Sparse rule columns hold absolute member indices, flags and bounds with their own initializer payloads. |
| Logical width | Compute each width after its dependencies. Sum record members and add the largest payload to the tag width for unions. Zero denotes no fixed encoding. |
| C++ export | Assign representations, header owners and include paths. Validate names, required representations, nested table ownership, packed widths and invalid storage values. |
| Lowering | Resolve emitted types, collect same-header forward declarations and visit required definitions in depth-first order. Check signed enum encodings when lowering packed fields. Append matching raw posts in encounter order. |
| Header assembly | Prepend forward declarations and use the completed declaration order for S7 schemas and readers. Reader and comment type lookups do not affect definition order. |
| Generation | Render IR to text and own C++ literal syntax and suffixes. Resolve and validate the supplied documentation roots before rendering the reference. |
| Publication | Validate all destinations before writing. Compare only the current compilation's artifacts and atomically replace each missing or changed file. |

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
    subgraph Local["Compiler::compile locals"]
        Load --> FrontEnd["CompilationFiles, tokens, forms and evaluator"]
        FrontEnd --> Analysis["SchemaAnalyzer"]
        Analysis --> Graph["TypeGraph"]
        Analysis --> Semantic["SemanticModel"]
        Analysis --> Requests["Bound C++ requests"]
        Analysis --> S7["S7Exports"]
    end
    Requests -->|Move file options, declarations and posts| Export
    Graph & Semantic --> Export["Validated C++ representations and ownership"]
    Graph & S7 --> Scheme["Scheme constructors"]
    Graph & S7 --> Reference["Scheme reference"]
    Caller -->|Reference path and root tags| Reference
    Export & Graph & Semantic --> Lowering["Traversal state and per-header emissions"]
    Lowering & S7 --> IR["C++ IR"]
    IR -->|Move out| Result["Caller owns artifacts"]
    Caller -->|Publication options| Publication
    Result --> Publication
```

Each header owns its file options, include path and forward declarations. Lowering reuses the
requested declaration list for definition order. Only active declarations retain required type IDs.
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
    Status["DiagnosticId"] -->|Default| Continue["Success"]
    Status -->|Zero-based diagnostic ID| Check
    Check -->|Result is DiagnosticId| Id["Original diagnostic ID"]
    Check -->|Result is ErrorOr| Err["err&lt;Result&gt; with original FailureId"]
```

`DiagnosticId{}` denotes success and holds the maximum `std::uint32_t` value. Diagnostic zero
is the first failure. `ErrorOr<T>` carries a value or a `FailureId`. Constructing a `FailureId`
from the success value terminates through `ioj::require`. Propagation uses the enclosing function or lambda's local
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
    Types["TypeGraph"] --> Members["Direct record members with type expressions"]
    Types --> Tags["Discriminator enum and payload types paired by ordinal"]
    Members & Tags --> Widths["Logical widths by type ID"]
    Types --> Export
    Members & Tags --> Fields["Walk members with offsets, prefixes and active cases"]
    Widths --> Fields
    Fields --> Resolve["Resolve emitted type expressions"]
    Resolve -->|Generated definition required| Visit["Visit before appending current emission"]
    Resolve -->|Eligible local pointer or reference| Forward["Deduplicate forward declarations"]
    Resolve --> IR["C++ IR"]
    Visit & Forward --> IR
    IR --> Includes["Collect include paths during rendering"]
    Domains["Integer ranges and enum codes"] --> Fields
    S7["S7Exports"] & Members --> Schema["One field per member in declaration order"]
    Schema --> Reference["Scheme reference"]
    Schema --> Register["Register record fields"]
    Types --> Selection["Resolved constructor member IDs in parameter order"]
    Selection & Schema --> Constructors["Require every member in order for Scheme constructors"]
    Register & Constructors --> Public["Public Scheme conveniences"]
    Schema & Export --> Metadata["RecordSchema and serialized enum keys"] --> IR
    S7 --> Rules["Sparse checks and allow-none ordinals"] --> Readers["Specialized readers"] --> IR
    Payloads["SemanticModel initializer payloads"] --> Defaults
    Defaults["Representable C++ initializers"] --> IR
    Types --> Columns["Direct table columns"]
    Columns --> Walk["Visit plain nested tables in declaration order"]
    Walk --> Names["Validate generated names"]
    Walk --> Views["Layout, nested schemas, views and equivalent values"] --> Resolve
    Types --> Groups["Authored group memberships and range requests"]
    Groups --> Ordered["Declaration order with aliases"] --> IR
    Groups --> Distinct["Distinct codes in numeric order"] --> IR
    Posts["Type IDs and raw C++ text"] --> Export["C++ export"] --> Lowering --> Resolve
```

The native reader and writer use field index `i` for member `i`. The generic reader decodes into
default-constructible records directly. For other aggregates it stages all fields, accumulates
errors and constructs the aggregate in declaration order after validation succeeds.

* Define all fixed language spellings in one generated `LanguageKeyword : std::uint8_t` enum.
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
