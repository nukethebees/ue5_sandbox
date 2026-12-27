# LispB compiler architecture

```mermaid
flowchart TD
    CMake --> CLI --> CompilationModules
    CompilationModules --> Lexer --> Parser --> Forms
    Forms --> Prefix["Process leading imports in each module"]
    Prefix --> Macros["Register each module's authored macro prefix"]
    Macros --> Expansion["Expand with read-only macro lookup"]
    Expansion --> Symbols["Append expanded definitions and types to each module in source order"]
    Symbols --> Imports["Check imported names"]
    Imports --> Interpreter["Construct interpreter"]
    Interpreter --> Evaluation
    subgraph Run["Interpreter::run()"]
        Evaluation["Allocate cycle flags and add macro prefixes to Exprs"] --> Definitions["Resolve definitions and publish ConstantIds"]
        Definitions -->|Release cycle flags| Builtins["Register built-ins"]
        Builtins --> Registration["Pre-register declared types in module and source order, tags before unions"]
        Registration -->|Registered TypeId and form| Dispatch["Evaluate type bodies in the same order"]
        Dispatch --> Tables["Check table cycles"]
        Tables --> Resolve["Resolve type definitions in graph registration order"]
        Resolve --> Widths["Check aggregate cycles and finalize logical widths"]
        Widths --> Publish["Publish declared TypeIds across all modules"]
        Publish -->|Release pre-registration slots| Binding["Bind C++ and S7 exports in module and source order"]
    end
    Widths --> Graph["TypeGraph with logical widths"]
    Binding --> Requests["C++ mappings, headers and posts"]
    Binding --> S7["S7Exports for constructors and readers"]
    S7 -->|Constructor ranges only| Scheme["One Scheme module per path"]
    Graph --> Scheme
    Graph --> Export["C++ export"]
    Requests --> Export
    Export -->|Validated requests and representations| Lowering["Lower each declaration once"]
    Graph --> Lowering
    Lowering --> Visit["Visit required definitions across headers"]
    Visit -->|Unvisited| Lowering
    Visit -->|Active| Cycle["Report qualified definition cycle"]
    Visit -->|Table requirements complete| Layout["Resolve physical layouts and lower owner"]
    Visit -->|Other requirements complete| Append["Append emission to owning header"]
    Layout --> Append
    Append --> Assembly["Assemble headers in definition order"]
    Assembly & S7 --> Readers[Native S7 schemas and readers] --> IR
    Assembly -->|Resolved column and packed layout checks| Checks["Optional static-check companion"] --> IR
    Assembly --> IR["Typed C++ IR"]
    IR --> Generation["Render C++ into OutputFiles"] --> Formatting["Format C++ contents"]
    Formatting --> Files["OutputFiles"]
    Scheme -->|Append after formatting if requested| Files
    Files --> Comparison["Compare with files on disk"]
    Comparison -->|Check| Report["Report missing or changed files"]
    Comparison -->|Compile| Publication["Write missing or changed files"]
```

| Stage | Contract |
| --- | --- |
| Lexer | Sole owner of character classification and literal decoding. Cache the generated `LanguageKeyword` classification alongside spelling and source spans; bare words remain symbol tokens. |
| Parser | Sole constructor of source syntax from tokens. |
| Inputs | Each module has one source file. `ModuleId` aliases `SourceFileId` so a module in `CompilationModules` and its file in `Sources` share a zero-based index. Intern all exact filename stems before lexing. |
| Imports | Each module's span owns its leading imports. Each row stores the provider's `ModuleId` and a token for the requested name and diagnostic span. Expansion rejects later imports. Lookup searches locally, then scans the consumer's span and checks only the first matching provider's own bindings. |
| Declarations | `ModuleLookups` owns one generated `ModuleDeclarations` table per module. Bulk passes iterate its columns directly via `declarations(ModuleId)`. Empty tables reserve no virtual memory. |
| Symbol lookup | `try_lookup()` returns an optional generated `ModuleSymbolId` pairing the owning `ModuleId` with a module-local row index. Given a valid ID, `form()`, `name()` and `keyword()` read that row directly. |
| Resolved symbols | `ModuleLookups` owns a separate optional `ResolvedSymbol` slot for each declaration row. Registration leaves new slots empty. `resolve()` publishes a `ConstantId` or `TypeId` once, according to the declaration kind. Macro slots stay empty. |
| Symbol registration | Both passes visit modules in input order and roots in source order. After validation, reject a name already registered in the same module. |
| Macro registration | The first pass visits only authored top-level `defmacro` forms. Validate each macro signature before checking for duplicates. Macro rows form a contiguous prefix of each module's table. |
| Expansion | Lookups are read-only and see only macros. Resolve each call in the module where its head token originated. Read parameters and bodies from `Forms`. Remove macro declarations and retain expanded definitions. Only authored top-level forms can introduce bindings with `define` or `defmacro`. |
| Ordinary registration | The second pass appends definitions and types from expanded roots. A conflict with a macro is reported on the ordinary declaration regardless of source order. Export forms have no symbol row. |
| Import checking | Before constructing the interpreter, reject conflicting bindings and require each provider to define every name requested from it. |
| Definitions | Visit definitions in module and source order. Resolve symbols from the token's originating module to preserve macro lexical scope. Recursively evaluate each unpublished definition's third child. Temporary flags by module and row detect cycles. Clear the flag on success or failure and release all flags after the eager pass succeeds. |
| Constants | The interpreter stores each successful result in `Constants` and publishes its `ConstantId`. Each reference materializes a new expression in `Exprs` from the typed value and original producing form. Quoted syntax also retains its operand. |
| Type pre-registration | Register built-ins, then declared types in module and source order. Validate each tag name and register the implicit enum immediately before its union. Store declared `TypeId` values temporarily by module and row. Built-ins and implicit tags have no symbol rows. |
| Type bodies | Evaluate declarations in registration order. Each `Type` expression carries its pre-registered `TypeId`. Look up named operands in the current module and read the provider's pre-registered ID. Only operands accept built-in `bool`. Operand evaluations receive only the form, so nested declarations produce `UnknownEvaluationForm`. |
| Semantic resolution | Validate every type regardless of output selection. Store member, column and enum-array types as `TypeId`. Check table cycles before resolving definitions in graph order. Check enum codes, tag coverage, enum groups, duplicate columns and flattened name collisions. |
| Type publication | Publish all declared types only after checking aggregate cycles and finalizing logical widths across the graph. Release temporary type slots before binding any exports. |
| Type graph | Own registered types, exact interned kebab-case names, declaration ranges, record members and ordered constructor member IDs. `Records` owns member initializers and their payloads. `TypeGraph::types()` visits registered types in order. Each type’s name is fixed at registration and stored in its kind’s partition. Payload-free cases use row zero. Indexed declarations use their `TypeLocalIdx`. Each nominal integer or floating-point scalar stores an inline base `TypeId`. These base types have no registration or metadata rows. |
| Output binding | Visit roots in module and source order. C++ maps, headers, posts and S7 targets look up names in the current module and read the provider's `resolved(id).type()`. Record each successful export in `Exprs`. Maps and headers claim each C++ type at most once across all modules. Posts bind to type IDs without claiming ownership. |
| S7 export | Bind after logical resolution. Both requests append type IDs, flags, reader includes and field ranges to shared columns for native generation. Sparse rule columns hold absolute member indices, flags and bounds with their own initializer payloads. |
| Scheme constructors | Each `constructors` request pairs an output path with a contiguous range of exported types. Only these ranges require valid constructor signatures and unreserved function names. Use type and member names directly for tags and fields. Check tag uniqueness across all generated modules in the compilation. |
| Logical width | Integer and floating-point scalars have no width rows. The integer base kind gives the signedness and its payload gives the width. Fundamental and nominal floating-point types derive their width from the format (32 or 64 bits). All other registered types have width rows. Compute aggregate widths after their dependencies. Sum record member widths and add the largest payload width to the tag width for unions. Zero denotes no fixed encoding. |
| Packed fields | `ioj::packed_pack` and `ioj::packed_extract` bit-cast floating-point values to and from unsigned integers of the same width. All fields share the same masking and shifting operations. |
| C++ export | A header owns generated definitions. A map supplies the native spelling and optional include. Ordinary record maps may raise natural alignment with a power-of-two `:alignment`. Nested tables may remain schema-only. Each physical column of an exported table requires a C++ representation. Validate generated names, packed widths and invalid storage values. |
| Lowering | Convert logical names to PascalCase types and enumerators or snake_case members and helpers. Preserve native mappings. Resolve emitted type IDs and visit required definitions in depth-first order. Check signed enum encodings when lowering packed fields. Append matching raw posts in encounter order. |
| Header assembly | Use the completed declaration order for S7 schemas, readers and static checks. Reader and comment type lookups do not affect definition order. A `.generated_static_checks.h` companion includes its owning header and emits resolved assertions in its namespace. Template-dependent assertions stay in their templates. |
| Generation | Render IR to text and own C++ literal syntax and suffixes. |
| Output files | `OutputFiles` stores equally sized `paths` and `contents` columns in output order. Each index pairs a path with its text. |
| Publication | Validate all destinations before writing. Compare only the current compilation's output files and atomically replace each missing or changed file. |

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
        Load --> FrontEnd["CompilationModules, tokens and forms"]
        FrontEnd --> Lookups["ModuleLookups"]
        FrontEnd --> Prefix["Process each module's leading imports"]
        Prefix -->|Provider ModuleId and name token| Lookups
        Prefix -->|Remaining root forms| Register["Register authored macros"]
        Lookups -->|Owns| ImportRows["Import spans, providers and name tokens"]
        Lookups -->|Owns by ModuleId| Tables["ModuleDeclarations per module"]
        Tables --> Columns["StringId names, FormId forms, LanguageKeyword keywords"]
        Lookups -->|Owns by ModuleId| Resolved["Optional ResolvedSymbol by local row"]
        Register -->|Start each module's table| Tables
        Lookups -->|Read each macro prefix| Macros["Temporary MacroEvaluator"]
        Macros -->|Expanded roots| Symbols["Register ordinary symbols"]
        Symbols -->|Append definition and type rows| Tables
        Lookups --> Imports["Check imports"]
        Imports -->|Success| Values["Interpreter"]
        Lookups -->|ModuleSymbolId identifies owner and local row| Values
        Values -->|Owns| Exprs
        Values -->|Owns| Constants
        Values -->|During definition evaluation| Active["Active flags by module and row"]
        Values -->|Until type publication| Types["Pre-registered TypeIds by module and row"]
        Values -->|Owns| Graph["TypeGraph"]
        Values -->|Owns| Requests["cpp::Requests"]
        Values -->|Owns| S7["S7Exports"]
        Values --> Run["Interpreter::run()"]
        Run -->|Validate tag names and register types| Graph
        Run -->|Store registered IDs| Types
        Types -->|Rows with a TypeId| Run
        Run -->|Declaration form and registered TypeId| Eval["Interpreter::eval()"]
        Eval -->|Store payload and root form| Exprs
        Exprs -->|ExprId| Eval
        Run -->|Eager pass| Definition["resolve_constant()"]
        Eval -->|Symbol reference| Definition
        Definition -->|Check for recursion| Active
        Definition -->|Evaluate unpublished definition| Eval
        Definition -->|Copy completed value from Exprs| Constants
        Definition -->|Publish ConstantId| Resolved
        Resolved -->|Existing ConstantId| Definition
        Constants -->|Materialize each reference| Exprs
        Eval -->|Registered declaration| Builders["Interpreter declaration builders"]
        Builders -->|Populate types| Graph
        Run -->|Resolve types, check cycles and finalize widths| Graph
        Types -->|Publish after validation of all modules| Resolved
        Run -->|After all types are published| Binding["Interpreter export handlers"]
        Builders & Binding -->|Evaluate operand form only| Eval
        Builders & Binding -->|Read payload by ExprId| Exprs
        Builders & Binding -->|Look up local and imported names| Lookups
        Builders -->|Read operand TypeId| Types
        Binding -->|Read published TypeId| Resolved
        Binding -->|Checked maps, headers and posts| Requests
        Binding -->|Checked constructors and readers| S7
    end
    Requests -->|Move file options, declarations and posts| Export
    Graph --> Export["Validated C++ representations and ownership"]
    Graph & S7 --> Scheme["Scheme constructors"]
    Export & Graph --> Lowering["Traversal state and per-header emissions"]
    Lowering & S7 --> IR["C++ IR"]
    IR -->|Render and format| Result["Caller owns OutputFiles"]
    Scheme -->|Append last| Result
    Caller -->|Publication options| Publication
    Result --> Publication
```

Each header owns its file options and include path. Lowering reuses the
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

## Expressions and provenance

```mermaid
flowchart LR
    Args["Arguments and for/list rows"] --> B["Local bindings from StringId to FormId"]
    B --> M["MacroEvaluator"]
    M --> F["Expanded FormId"]
    F --> T["Source span and expansion trace"]
    F --> E["Interpreter::eval"]
    E --> V["ExprId"]
    subgraph Exprs
        V --> Row["ExprKind and kind-local index"]
        Row -->|Every kind| Root["root_forms_ holds the producing FormId"]
        Row -->|Literal| Scalar["Integer, float32, float64, boolean or string column"]
        Row -->|Syntax| Operand["quoted_forms_ holds the operand FormId"]
        Row -->|Type| TypeValue["type_values_ holds the declared TypeId"]
        Row -->|Macro or export| Result["types_ holds the expression result TypeId"]
    end
    Root --> T
```

Template literals retain their token payloads and source spans. Each macro invocation searches
its bindings from the innermost row out to the parameters.

A quote retains the entire quote form as its root. Folding `(+ 1 2)` produces an
`IntegerLiteral` with value `3` and the addition as its root. A diagnostic that reads
the origin through a definition still points to the addition.

## Code generation

```mermaid
flowchart LR
    Types["TypeGraph"] --> Members["Record members with type IDs"]
    Types --> Tags["Discriminator enum and payload types paired by ordinal"]
    Members & Tags --> Widths["Logical widths by type ID"]
    Types --> Export
    Members & Tags --> Fields["Walk members with offsets, prefixes and active cases"]
    Widths --> Fields
    Fields --> Resolve["Resolve emitted type IDs"]
    Resolve -->|Generated definition required| Visit["Visit before appending current emission"]
    Resolve --> IR["C++ IR"]
    Visit --> IR
    IR --> Includes["Collect include paths during rendering"]
    Domains["Integer ranges and enum codes"] --> Fields
    S7["S7Exports"] & Members --> Schema["One field per member in declaration order"]
    Types --> Selection["Resolved constructor member IDs in parameter order"]
    Selection & Schema --> Constructors["Require every member in order for Scheme constructors"]
    Constructors --> Public["Public Scheme conveniences"]
    Schema & Export --> Metadata["RecordSchema and serialized enum keys"] --> IR
    S7 --> Rules["Sparse checks and allow-none ordinals"] --> Readers["Specialized readers"] --> IR
    Members -->|Initializer payloads| Defaults
    Defaults["Representable C++ initializers"] --> IR
    Types --> Columns["Table columns with type IDs"]
    Columns --> Walk["Visit nested tables in declaration order"]
    Walk --> Leaves["Flatten paths into typed physical columns"]
    Leaves --> Names["Check flattened names against owner operations and storage"]
    Leaves -->|Physical column types| Resolve
    Visit & Export --> Layout["Cache Windows x86-64 size and alignment by representation"]
    Layout --> ABI["Check SoaColumn, size, alignment and memory constants in the companion"] --> IR
    Names & Layout --> Regions["Compute each region and payload offset"]
    Regions --> Commit["Group by element size and take each group's maximum padding"]
    Commit --> Owner["Move-only owner with minimum group limit and one shared capacity"] --> IR
    Types --> Groups["Authored group memberships and range requests"]
    Groups --> Ordered["Declaration order with aliases"] --> IR
    Groups --> Distinct["Distinct codes in numeric order"] --> IR
    Posts["Type IDs and raw C++ text"] --> Export["C++ export"] --> Lowering --> Resolve
```

## Physical table storage

LispB lays out records in declaration order with member and trailing padding. Scalar storage
uses the selected C++ representation. Enum arrays use the element stride and enum count.
Logical widths remain independent. Lowering rejects unknown layouts, overflow, alignments
above 64 bytes and tables with more than 1,024 physical columns.

```mermaid
flowchart TD
    Empty["Default or moved from · null pointers, size and capacity zero"]
    Empty -->|First positive reserve or checked resize within max_size| Reserve["Reserve 2 GiB per column with 64 KiB gaps between regions"]
    Reserve --> Pointers["Cache laundered pointers at region i + i × 64 bytes"]
    Pointers -->|Previous extents are zero| Grow["Round requested bytes up once per group"]
    Grow --> Commit["Commit the increase in each region of each growing group"]
    Commit --> Ready["Capacity is the minimum usable group row count"]
    Ready -->|Reserve or checked resize beyond capacity within max_size| Previous["Recover previous group extents from capacity"] --> Grow
    Ready -->|Resize within capacity or reset| Count["Change only the row count"] --> Ready
    Ready -->|Transfer storage to another owner| Empty
```

Region `i` starts at `i × (2 GiB + 64 KiB)`. The reservation ends at the last region's
end. Gaps remain uncommitted. Columns of element size `s` share the largest payload padding
`p = max(i × 64)` in their group for commitment only. The group row limit is
`floor((2 GiB − p) / s)`. The smallest limit determines `max_size()`.

Keep both offsets. The gap varies higher virtual address bits across streams, reducing
potential L1 way-predictor conflicts on Zen 3. The padding spreads same-row accesses
across L1 cache sets. The spacing experiment (`19ff5283f`, Ryzen 7 5800X3D, 4,096 rows)
used identical compiled loops for all layouts. The table shows median elapsed times.

| Region stride | Padding step | Laser narrow update | 13-column write probe |
|---|---:|---:|---:|
| 2 GiB | 64 B | 2,553 ns | 24.85 µs |
| 2 GiB + 64 KiB | 0 B | 757 ns | 117.45 µs |
| 2 GiB + 64 KiB | 64 B | 419 ns | 14.27 µs |

For positive rows, `extent(rows)` rounds `rows × s + p` up to 64 KiB. After growth to
`R` rows, each group has extent `E = extent(R)`. Shared capacity `C` satisfies
`R ≤ C ≤ floor((E − p) / s)`, so `E ≤ extent(C) ≤ E` even for groups with spare rows.

Physical elements and their subobjects must support implicit lifetime. Elements must be
trivially copyable, copy constructible, copy assignable and destructible. Insertion returns
the first row. `resize_uninitialised` reserves capacity as needed before setting the row count.
`unchecked_resize` requires the new size to fit within capacity. Reset sets the count to zero.
Resizing and resetting preserve column addresses and written values without initialising rows
or decommitting storage. Consumers must assign complete values before reading, copying or
modifying them, including through packed setters and swap removal.

## Native readers and generation conventions

The native reader and writer use field index `i` for member `i`. The generic reader decodes into
default-constructible records directly. For other aggregates it stages all fields, accumulates
errors and constructs the aggregate in declaration order after validation succeeds.

* Define all fixed language spellings in one generated `LanguageKeyword : std::uint8_t` enum.
  Each consumer dispatches on cached declaration heads and property names. Generated groups
  constrain registration, macro names and keyword values. Open identifiers and metadata-owned
  property names remain strings.
* `TypeId` is a packed tagged union with `TypeKind` in bits 31–24. Use the generated
  case factories and accessors. Zero denotes `Boolean`. Represent absence with
  `std::optional<TypeId>`.

  | Case | Payload in bits 23–0 |
  | --- | --- |
  | `Boolean`, `Macro`, `ExportCpp`, `ExportS7` | Zero |
  | `SignedInteger`, `UnsignedInteger` | `BitWidth` from 1 to 64 in bits 6–0, with bits 23–7 zero |
  | `FloatingPoint` | `FloatingPointFormat` in bit 0, with bits 23–1 zero |
  | Indexed declarations including `IntegerScalar` and `FloatingPointScalar` | 24-bit `TypeLocalIdx` |

* Emit compiler-owned symbols through typed CppIR and its scope-aware renderer. Do not bypass resolution
  with qualified names in text or local namespace stripping. Opaque text is for authored C++ or syntax
  the IR cannot express.
* Keep generated code simple and debuggable. Reuse column packs for repetitive typed SoA operations
  when this reduces total code; emit schema-specific behavior explicitly. Avoid additional type
  description systems or elaborate template frameworks.

[Authoring and compiler commands](README.md)
